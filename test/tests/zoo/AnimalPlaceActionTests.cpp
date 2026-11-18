/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAnimalFixture.h"
#include "ZooTestData.h"

#include <openrct2/Context.h>
#include <openrct2/Date.h>
#include <openrct2/Game.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/scenery/WallRemoveAction.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Finance.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/actions/AnimalRemoveAction.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>
#include <openrct2/zoo/entity/Animal.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooAnimalPlace : public ZooAnimalFixture
{
protected:
    GameActions::Result run(const GameActions::GameAction& action)
    {
        gInUpdateCode = true;
        auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        return result;
    }

    GameActions::Result place(const TileCoordsXY& tile)
    {
        return run(AnimalPlaceAction(tile.toCoordsXY(), capybara));
    }

    size_t animalCount()
    {
        return gameState().entities.getEntityListCount(EntityType::animal);
    }

    Animal* firstAnimal()
    {
        for (auto* animal : EntityList<Animal>())
            return animal;
        return nullptr;
    }

    StringId errorMessage(const GameActions::Result& result)
    {
        return std::get<StringId>(result.errorMessage);
    }
};

TEST_F(ZooAnimalPlace, SucceedsInsideClosedFence)
{
    buildPark();
    const AnimalPlaceAction action(TileCoordsXY{ 5, 5 }.toCoordsXY(), capybara);

    // Query never changes the game.
    ASSERT_EQ(GameActions::Query(&action, gameState()).error, GameActions::Status::ok);
    EXPECT_EQ(animalCount(), 0u);
    EXPECT_TRUE(GetZooState(gameState()).enclosures.all().empty());

    auto result = run(action);
    ASSERT_EQ(result.error, GameActions::Status::ok);
    ASSERT_EQ(animalCount(), 1u);
    auto* animal = firstAnimal();
    EXPECT_EQ(TileCoordsXY(CoordsXY{ animal->x, animal->y }), TileCoordsXY(5, 5));
    EXPECT_EQ(animal->getLocation(), tileCentre({ 5, 5 }));
    EXPECT_EQ(animal->speciesIndex, capybara);
    const auto* home = enclosure(animal->enclosure);
    ASSERT_NE(home, nullptr);
    EXPECT_EQ(home->tiles.size(), 16u);

    // A second animal in the same region joins the same enclosure.
    ASSERT_EQ(place({ 7, 7 }).error, GameActions::Status::ok);
    tick(1);
    EXPECT_EQ(GetZooState(gameState()).enclosures.all().size(), 1u);
}

TEST_F(ZooAnimalPlace, FailsInOpenFence)
{
    buildPark();
    const auto z = MapGetSurfaceElementAt(TileCoordsXY{ 7, 5 })->getBaseZ();
    ASSERT_EQ(run(GameActions::WallRemoveAction({ TileCoordsXY{ 7, 5 }.toCoordsXY(), z, 2 })).error, GameActions::Status::ok);

    auto result = place({ 5, 5 });
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(errorMessage(result), STR_ZOO_AREA_NOT_ENCLOSED);
    EXPECT_EQ(animalCount(), 0u);
    EXPECT_TRUE(GetZooState(gameState()).enclosures.all().empty());

    // Open land outside any fence fails the same way.
    EXPECT_EQ(errorMessage(place({ 12, 12 })), STR_ZOO_AREA_NOT_ENCLOSED);
}

TEST_F(ZooAnimalPlace, FailsOnPath)
{
    buildPark();
    auto result = place({ 5, 3 });
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(errorMessage(result), STR_ZOO_ENCLOSURE_HAS_PATH);
    EXPECT_EQ(animalCount(), 0u);
}

TEST_F(ZooAnimalPlace, ChargesPrice)
{
    buildPark();
    const auto cashBefore = gameState().park.cash;

    auto result = place({ 5, 5 });
    ASSERT_EQ(result.error, GameActions::Status::ok);
    EXPECT_EQ(result.cost, 4000);
    EXPECT_EQ(result.expenditure, ExpenditureType::animalTrade); // D-1908
    EXPECT_EQ(gameState().park.cash, cashBefore - 4000);
}

TEST_F(ZooAnimalPlace, FailsWhenUnaffordable)
{
    buildPark();
    gameState().park.cash = 3999;

    auto result = place({ 5, 5 });
    EXPECT_EQ(result.error, GameActions::Status::insufficientFunds);
    EXPECT_EQ(animalCount(), 0u);
    EXPECT_EQ(gameState().park.cash, 3999);
}

TEST_F(ZooAnimalPlace, FailsForUnloadedSpecies)
{
    buildPark();
    // Scripted parks load every species, so step well past them.
    constexpr ObjectEntryIndex kUnloadedOffset = 50;
    auto result = run(
        AnimalPlaceAction(TileCoordsXY{ 5, 5 }.toCoordsXY(), static_cast<ObjectEntryIndex>(capybara + kUnloadedOffset)));
    EXPECT_EQ(result.error, GameActions::Status::invalidParameters);
    EXPECT_EQ(animalCount(), 0u);
}

TEST_F(ZooAnimalPlace, SurvivesNetworkSerialisation)
{
    buildPark();
    const AnimalPlaceAction original(TileCoordsXY{ 6, 6 }.toCoordsXY(), capybara);

    // Clone round-trips the parameters through DataSerialiser, as the network does.
    auto copy = GameActions::Clone(&original);
    ASSERT_EQ(copy->GetType(), GameCommand::placeAnimal);
    gInUpdateCode = true;
    auto result = GameActions::Execute(copy.get(), gameState());
    gInUpdateCode = false;
    ASSERT_EQ(result.error, GameActions::Status::ok);
    auto* animal = firstAnimal();
    ASSERT_NE(animal, nullptr);
    EXPECT_EQ(animal->getLocation(), tileCentre({ 6, 6 }));
    EXPECT_EQ(animal->speciesIndex, capybara);

    auto removeCopy = GameActions::Clone(std::make_unique<AnimalRemoveAction>(animal->id).get());
    EXPECT_EQ(removeCopy->GetType(), GameCommand::removeAnimal);
}

TEST_F(ZooAnimalPlace, RemoveDissolvesEmptyEnclosure)
{
    buildPark();
    ASSERT_EQ(place({ 5, 5 }).error, GameActions::Status::ok);
    tick(1);
    ASSERT_EQ(GetZooState(gameState()).enclosures.all().size(), 1u);
    const auto id = firstAnimal()->id;

    const AnimalRemoveAction remove(id);
    ASSERT_EQ(GameActions::Query(&remove, gameState()).error, GameActions::Status::ok);
    EXPECT_EQ(animalCount(), 1u);
    ASSERT_EQ(run(remove).error, GameActions::Status::ok);
    EXPECT_EQ(animalCount(), 0u);

    tick(1);
    EXPECT_TRUE(GetZooState(gameState()).enclosures.all().empty());

    // Removing it again fails cleanly.
    EXPECT_EQ(run(AnimalRemoveAction(id)).error, GameActions::Status::invalidParameters);
}

// M12 (D-2203): buying never closes. Late in year 3 of a starter scenario (mid-June: about day 600), with no cheats,
// a researched species is still offered by the placement tool (it lists species by IsSpeciesAvailable) and bought at
// its price, booked to animal trade; research stays the only gate.
TEST_F(ZooAnimalPlace, ResearchedSpeciesBuyableOnAnyDay)
{
    constexpr uint32_t kJuneOfYear3 = MONTH_COUNT * 2 + MONTH_JUNE;
    constexpr uint16_t kMidMonth = 0x8000;
    const auto& scenario = StarterScenarios().front();
    ASSERT_FALSE(scenario.uninvented.empty());
    ASSERT_TRUE(context->LoadParkFromFile(
        std::string(ZOO_SOURCE_DATA_DIR) + "/scenarios/" + std::string(scenario.id) + ".park", false, true));
    auto& gs = gameState();
    gs.date = Date{ kJuneOfYear3, kMidMonth };
    ASSERT_FALSE(isInEditorMode());
    ASSERT_FALSE(gs.cheats.ignoreResearchStatus);
    ASSERT_FALSE(gs.cheats.sandboxMode);
    const auto& pens = GetZooState(gs).enclosures.all();
    ASSERT_FALSE(pens.empty());
    const auto tile = pens.front().tiles.front();

    auto& objects = GetContext()->GetObjectManager();
    const auto researched = objects.GetLoadedObjectEntryIndex(scenario.invented.front());
    const auto* species = objects.GetLoadedObject<AnimalObject>(researched);
    ASSERT_NE(species, nullptr);
    const auto price = species->getSpecies().price;
    gs.park.cash = price * 2; // takings by year 3 (M12 starts its scenarios short of cash, D-2208)
    const auto cashBefore = gs.park.cash;
    const auto tradeBefore = gs.park.expenditureTable[0][EnumValue(ExpenditureType::animalTrade)];
    ASSERT_GE(cashBefore, price);

    EXPECT_TRUE(IsSpeciesAvailable(gs, researched)) << "the placement tool lists it";
    EXPECT_EQ(run(AnimalPlaceAction(tile.toCoordsXY(), researched)).error, GameActions::Status::ok);
    EXPECT_EQ(gs.park.cash, cashBefore - price);
    EXPECT_EQ(gs.park.expenditureTable[0][EnumValue(ExpenditureType::animalTrade)], tradeBefore - price);

    const auto uninvented = objects.GetLoadedObjectEntryIndex(scenario.uninvented.front());
    EXPECT_FALSE(IsSpeciesAvailable(gs, uninvented));
    const auto refused = run(AnimalPlaceAction(tile.toCoordsXY(), uninvented));
    EXPECT_EQ(refused.error, GameActions::Status::disallowed);
    EXPECT_EQ(errorMessage(refused), STR_ZOO_SPECIES_NOT_RESEARCHED);
}
