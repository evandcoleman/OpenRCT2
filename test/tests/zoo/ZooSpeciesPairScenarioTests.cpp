/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Six-species plan, step I1 (D-3620..D-3629): the ring-tailed lemur and the red panda, each end to end. The real
// property values, placement in a pen and refusal in the other kinds of exhibit, welfare answering to what the species
// needs, a breeding birth, and guests watching it. The no-teleport motion trace is ZooAnimalMotion over
// kWalkerObjectIds, and the m5 pens are ZooSpeciesScenario over kSpeciesCases.

#include "ZooExhibitFixture.h"
#include "ZooTestData.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/peep/PeepActionFormat.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>

#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kTreeId = "zoo.scenery_small.tree";
    constexpr TileCoordsXY kViewTile{ 5, 3 }; // on the path along y = 3, facing the exhibit across its +y edge
    constexpr uint32_t kMaxTicksToStartViewing = 600;
    constexpr uint32_t kMaxTicksToBirth = 1200;

    struct PairSpecies
    {
        std::string_view name; // the gtest case name
        std::string_view id;
        std::string_view plural; // "Watching the <plural>"
        uint8_t groupMin;        // its group need, and so a lone animal's social score is 255 / groupMin
        // D-3624, D-3625, D-3620: the real values, in raw money64 (a tenth of a pound).
        money64 price;
        uint8_t appeal;
        money64 feedCost;
        uint8_t space;
        uint8_t barrier;
        int32_t standingHeight;
        uint8_t foliagePercent; // for the bare-pen welfare check
    };

    constexpr PairSpecies kPair[] = {
        { "Lemur", "zoo.animal.ring_tailed_lemur", "ring-tailed lemurs", 4, 6000, 66, 16, 2, 2, 18, 60 },
        { "RedPanda", "zoo.animal.red_panda", "red pandas", 1, 7000, 68, 18, 4, 2, 12, 70 },
    };

    std::string CaseName(const testing::TestParamInfo<PairSpecies>& info)
    {
        return std::string(info.param.name);
    }

    std::string ActionText(const Guest& guest)
    {
        Formatter ft;
        formatPeepActionTo(guest, ft, false);
        return FormatStringIDLegacy(STR_STRINGID, ft.Data());
    }
} // namespace

class ZooSpeciesScenarioPair : public ZooExhibitFixture, public testing::WithParamInterface<PairSpecies>
{
protected:
    ObjectEntryIndex species = kObjectEntryIndexNull;

    void SetUp() override
    {
        ZooExhibitFixture::SetUp();
        context->GetSimModules().attractions().setViewAttemptChance(Sim::AttractionRegistry::kViewAttemptAlways);
    }

    void load()
    {
        species = loadSpeciesObject(GetParam().id);
        ASSERT_NE(species, kObjectEntryIndexNull);
    }

    GameActions::Result queryPlace(const TileCoordsXY& tile)
    {
        const AnimalPlaceAction action(tile.toCoordsXY(), species);
        return GameActions::Query(&action, gameState());
    }

    Animal* place(const TileCoordsXY& tile, AnimalSex sex)
    {
        gInUpdateCode = true;
        const AnimalPlaceAction action(tile.toCoordsXY(), species, static_cast<uint8_t>(sex));
        const auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        EXPECT_EQ(result.error, GameActions::Status::ok);
        if (result.error != GameActions::Status::ok)
            return nullptr;
        return gameState().entities.getEntity<Animal>(result.getData<AnimalPlaceActionResult>().animalId);
    }

    const AnimalSpecies& data()
    {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(species)->getSpecies();
    }

    const SpeciesWelfareTargets& targets(EnclosureId pen)
    {
        const auto* found = GetZooState(gameState()).findWelfareTargets(pen, species);
        EXPECT_NE(found, nullptr);
        static const SpeciesWelfareTargets none{};
        return found != nullptr ? *found : none;
    }

    // Animals' needs held full each tick, so welfare is what the test says, and no dung.
    void step()
    {
        for (auto* animal : EntityList<Animal>())
        {
            animal->fullness = animal->thirst = animal->space = animal->enrichment = Animal::kMaxNeed;
            animal->health = animal->habitat = animal->social = animal->welfare = Animal::kMaxNeed;
        }
        gameStateUpdateLogic();
        clearDung();
    }
};

TEST_P(ZooSpeciesScenarioPair, CarriesTheRealValues)
{
    load();
    const auto& s = data();
    EXPECT_EQ(s.price, GetParam().price);
    EXPECT_EQ(s.appeal, GetParam().appeal);
    EXPECT_EQ(s.feedCostPerRation, GetParam().feedCost);
    EXPECT_EQ(s.spacePerAnimal, GetParam().space);
    EXPECT_EQ(s.habitat.barrierStrength, GetParam().barrier);
    EXPECT_EQ(s.standingHeight, GetParam().standingHeight);
    EXPECT_EQ(s.habitat.groupMin, GetParam().groupMin);
    EXPECT_FALSE(s.habitat.exclusive);
}

TEST_P(ZooSpeciesScenarioPair, IsPlacedInAPenAndRefusedInAnAviaryAndAWaterExhibit)
{
    buildPen();
    load();
    EXPECT_EQ(queryPlace({ 5, 5 }).error, GameActions::Status::ok);

    buildAviary();
    load();
    const auto aviary = queryPlace({ 5, 4 });
    EXPECT_NE(aviary.error, GameActions::Status::ok);
    EXPECT_EQ(std::get<StringId>(aviary.errorMessage), STR_ZOO_NEEDS_PEN_EXHIBIT);

    buildWaterExhibit();
    load();
    const auto water = queryPlace({ 5, 4 });
    EXPECT_NE(water.error, GameActions::Status::ok);
    EXPECT_EQ(std::get<StringId>(water.errorMessage), STR_ZOO_NEEDS_PEN_EXHIBIT);
}

// Foliage and group size are the unmet needs of a bare pen; meeting them lifts the scores to full.
TEST_P(ZooSpeciesScenarioPair, WelfareAnswersToFoliageAndGroup)
{
    buildPen();
    load();
    const auto pen = encloseAround({ 5, 5 });
    ASSERT_FALSE(pen.IsNull());
    ASSERT_NE(spawnAnimal({ 4, 4 }, pen, species), nullptr);
    tick(1);
    EXPECT_EQ(targets(pen).habitat.foliage, 0) << "a bare pen";
    EXPECT_EQ(targets(pen).social, 255 / GetParam().groupMin) << "one of the group it wants";

    Zoo::ScriptedParkBuilder builder(gameState(), *context);
    for (int32_t y = kExhibitMin.y; y <= kExhibitMax.y; y++)
        for (int32_t x = kExhibitMin.x; x <= kExhibitMax.x; x++)
            builder.scenery({ x, y }, kTreeId);
    const auto planted = builder.finish();
    ASSERT_TRUE(planted.success) << planted.error;
    for (uint8_t i = 1; i < GetParam().groupMin; i++)
        ASSERT_NE(spawnAnimal({ 4 + i, 4 }, pen, species), nullptr);
    GetZooState(gameState()).habitatsDirty = true;
    tick(1);
    EXPECT_EQ(targets(pen).habitat.foliage, 255) << "foliage on every tile, over the density it asks for";
    EXPECT_EQ(targets(pen).social, 255) << "a full group";
}

TEST_P(ZooSpeciesScenarioPair, ABreedingPairProducesABirthInsideItsPen)
{
    buildPen();
    load();
    ASSERT_NE(place({ 5, 5 }, AnimalSex::male), nullptr);
    auto* mother = place({ 7, 7 }, AnimalSex::female);
    ASSERT_NE(mother, nullptr);
    const auto& life = *data().lifecycle;
    mother->litter = life.litterMin;
    mother->pregnancyDays = static_cast<uint16_t>(life.gestationDays - 1);
    const auto motherId = mother->id;
    const auto pen = encloseAround({ 5, 5 });
    ASSERT_FALSE(pen.IsNull());

    std::vector<EntityId> young;
    for (uint32_t t = 0; t < kMaxTicksToBirth && young.empty(); t++)
    {
        step();
        for (auto* animal : EntityList<Animal>())
            if (animal->ageDays == 0 && animal->lifespanDays > 0)
                young.push_back(animal->id);
    }
    ASSERT_EQ(young.size(), life.litterMin);
    EXPECT_EQ(GetZooState(gameState()).lifecycleTotals.births, life.litterMin);
    mother = gameState().entities.getEntity<Animal>(motherId);
    ASSERT_NE(mother, nullptr);
    EXPECT_FALSE(mother->isPregnant());
    const auto* object = context->GetObjectManager().GetLoadedObject<AnimalObject>(species);
    for (const auto id : young)
    {
        const auto* baby = gameState().entities.getEntity<Animal>(id);
        ASSERT_NE(baby, nullptr);
        EXPECT_EQ(baby->getLocation(), mother->getLocation()) << "born where its mother stands";
        EXPECT_EQ(baby->enclosure, pen);
        EXPECT_EQ(baby->lifeStage(object), LifeStage::juvenile);
    }
}

TEST_P(ZooSpeciesScenarioPair, GuestsWatchingItSayWatchingThePlural)
{
    buildPen();
    load();
    const auto pen = encloseAround({ 6, 6 });
    ASSERT_FALSE(pen.IsNull());
    for (uint8_t i = 0; i < std::max<uint8_t>(2, GetParam().groupMin); i++)
    {
        auto* animal = spawnAnimal({ 6, 6 }, pen, species);
        ASSERT_NE(animal, nullptr);
        animal->welfare = Animal::kMaxNeed;
    }
    clearDung();

    const auto location = tileCentre(kViewTile);
    auto* guest = Guest::generate(location);
    ASSERT_NE(guest, nullptr);
    guest->outsideOfPark = false;
    ASSERT_EQ(guest->place(TileCoordsXYZ(location), true).error, GameActions::Status::ok);
    const auto guestId = guest->id;
    const auto viewing = [&] {
        const auto* g = gameState().entities.getEntity<Guest>(guestId);
        return g->state == PeepState::watching && (g->currentSeat & kSeatFlagAttraction) != 0;
    };
    for (uint32_t i = 0; i < kMaxTicksToStartViewing && !viewing(); i++)
        tick(1);
    ASSERT_TRUE(viewing());
    EXPECT_EQ(ActionText(*gameState().entities.getEntity<Guest>(guestId)), "Watching the " + std::string(GetParam().plural));
}

INSTANTIATE_TEST_SUITE_P(Pair, ZooSpeciesScenarioPair, testing::ValuesIn(kPair), CaseName);
