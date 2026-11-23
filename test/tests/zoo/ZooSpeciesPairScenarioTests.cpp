/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Six-species plan, steps I1 to I3 (D-3620..D-3629), and round 2 pair 1 (D-3655..D-3657): the ring-tailed lemur, the red
// panda, the giraffe, the red kangaroo, the lion, the elephant, the gorilla and the white rhino, each end to end. The real
// property values, placement in a pen and refusal in the other kinds of exhibit, welfare answering to what the species
// needs, a breeding birth, and guests watching it. The no-teleport motion trace is ZooAnimalMotion over
// kWalkerObjectIds, and the m5 pens are ZooSpeciesScenario over kSpeciesCases.

#include "FakeEnclosureMapView.h"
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
#include <openrct2/zoo/enclosure/BarrierSecurity.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/enclosure/ExhibitKind.h>
#include <openrct2/zoo/enclosure/PlacementCheck.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/welfare/Compatibility.h>
#include <openrct2/zoo/object/AnimalObject.h>

#include <array>
#include <cmath>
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
        uint8_t groupMax;
        // D-3624, D-3625, D-3620: the real values, in raw money64 (a tenth of a pound).
        money64 price;
        uint8_t appeal;
        money64 feedCost;
        uint8_t space;
        uint8_t barrier;
        int32_t standingHeight;
        uint8_t foliagePercent; // for the bare-pen welfare check
        bool exclusive;         // D-3622: shares a pen with its own kind only
    };

    constexpr PairSpecies kPair[] = {
        { "Lemur", "zoo.animal.ring_tailed_lemur", "ring-tailed lemurs", 4, 10, 6000, 66, 16, 2, 2, 18, 60, false },
        { "RedPanda", "zoo.animal.red_panda", "red pandas", 1, 2, 7000, 68, 18, 4, 2, 12, 70, false },
        { "Giraffe", "zoo.animal.giraffe", "giraffes", 3, 6, 14000, 76, 32, 10, 2, 32, 25, false },
        { "RedKangaroo", "zoo.animal.red_kangaroo", "red kangaroos", 3, 10, 6500, 62, 22, 5, 2, 16, 15, true },
        { "Lion", "zoo.animal.lion", "African lions", 2, 5, 18000, 78, 40, 10, 3, 12, 25, true },
        { "Elephant", "zoo.animal.elephant", "Asian elephants", 2, 5, 32000, 82, 50, 16, 3, 25, 25, false },
        // Round 2 (D-3655): the gorilla and the white rhino, neither exclusive.
        { "Gorilla", "zoo.animal.gorilla", "Western lowland gorillas", 3, 8, 22000, 79, 34, 8, 3, 13, 60, false },
        { "WhiteRhino", "zoo.animal.white_rhino", "Southern white rhinos", 2, 5, 21000, 76, 46, 14, 3, 22, 15, false },
    };

    std::string CaseName(const testing::TestParamInfo<PairSpecies>& info)
    {
        return std::string(info.param.name);
    }

    // The habitat block of a committed species, read from its object.json without loading it into a park.
    HabitatPreferences CommittedHabitat(std::string_view id)
    {
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), true);
        EXPECT_NE(object, nullptr) << id;
        return object == nullptr ? HabitatPreferences{} : static_cast<AnimalObject&>(*object).getSpecies().habitat;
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
    EXPECT_EQ(s.habitat.groupMax, GetParam().groupMax);
    EXPECT_EQ(s.habitat.exclusive, GetParam().exclusive);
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

// A pen holds one animal per `spacePerAnimal` tiles, and a newborn needs room (Lifecycle.cpp), so the pen is big enough for a
// pair and their young of the roomiest species: the elephant's 16 tiles each, in the 30-tile exhibit, would hold one.
// The rhino's 14 and the gorilla's 8 fit the same 54-tile pen.
TEST_P(ZooSpeciesScenarioPair, ABreedingPairProducesABirthInsideItsPen)
{
    Zoo::ScriptedParkBuilder builder(gameState(), *context);
    StartPark(builder);
    builder.fenceRect(kExhibitMin, { 13, 12 }, kSteelFenceId);
    const auto built = builder.finish();
    ASSERT_TRUE(built.success) << built.error;
    loadSpecies();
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

// D-3622: the kangaroo shares a pen with its own kind only, so the placement tool warns of any other resident, the
// zebra and the lemur included; the giraffe keeps the zebra's savanna and herbivore tags, so it shares with the zebra.
class ZooSpeciesSharing : public ZooExhibitFixture
{
protected:
    // The placement warning for `newcomer` in the pen holding one `resident`, as the player's tool computes it.
    StringId placementWarning(std::string_view newcomer, std::string_view resident)
    {
        buildPen();
        const auto residentIndex = loadSpeciesObject(resident);
        const auto newcomerIndex = loadSpeciesObject(newcomer);
        EXPECT_NE(residentIndex, kObjectEntryIndexNull);
        EXPECT_NE(newcomerIndex, kObjectEntryIndexNull);
        const auto pen = encloseAround({ 5, 5 });
        EXPECT_FALSE(pen.IsNull());
        EXPECT_NE(spawnAnimal({ 5, 5 }, pen, residentIndex), nullptr);
        tick(1);
        const SpeciesLookup lookup = [this](ObjectEntryIndex index) {
            return context->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        };
        const auto species = SpeciesPlacementAt(GetZooState(gameState()), { 5, 5 }, newcomerIndex, lookup);
        EXPECT_EQ(species.residents.size(), 1u);
        const auto check = CheckAnimalPlacement(EnclosureMapView{}, { 5, 5 }, {}, species);
        EXPECT_TRUE(check.enclosed) << "a warning, never a block";
        return check.warning;
    }
};

TEST_F(ZooSpeciesSharing, KangarooSharesWithKangaroosOnly)
{
    constexpr std::string_view kKangaroo = "zoo.animal.red_kangaroo";
    EXPECT_EQ(placementWarning(kKangaroo, kKangaroo), kStringIdNone);
    EXPECT_EQ(placementWarning(kKangaroo, "zoo.animal.zebra"), STR_ZOO_INCOMPATIBLE_SPECIES);
    EXPECT_EQ(placementWarning("zoo.animal.zebra", kKangaroo), STR_ZOO_INCOMPATIBLE_SPECIES);
    EXPECT_EQ(placementWarning(kKangaroo, "zoo.animal.capybara"), STR_ZOO_INCOMPATIBLE_SPECIES);
}

// The exclusive flag's whole job: a species that lists no group would otherwise mix with the kangaroo.
TEST_F(ZooSpeciesSharing, KangarooRefusesAnUngroupedSpeciesThatTheGiraffeAccepts)
{
    buildPen();
    const auto kangaroo = loadSpeciesObject("zoo.animal.red_kangaroo");
    const auto giraffe = loadSpeciesObject("zoo.animal.giraffe");
    ASSERT_NE(kangaroo, kObjectEntryIndexNull);
    ASSERT_NE(giraffe, kObjectEntryIndexNull);
    const HabitatPreferences ungrouped{};
    auto& objects = context->GetObjectManager();
    EXPECT_FALSE(AreCompatible(objects.GetLoadedObject<AnimalObject>(kangaroo)->getSpecies().habitat, ungrouped));
    EXPECT_FALSE(AreCompatible(ungrouped, objects.GetLoadedObject<AnimalObject>(kangaroo)->getSpecies().habitat));
    EXPECT_TRUE(AreCompatible(objects.GetLoadedObject<AnimalObject>(giraffe)->getSpecies().habitat, ungrouped));
}

TEST_F(ZooSpeciesSharing, GiraffeSharesWithTheZebraButNotTheFlamingo)
{
    constexpr std::string_view kGiraffe = "zoo.animal.giraffe";
    EXPECT_EQ(placementWarning(kGiraffe, "zoo.animal.zebra"), kStringIdNone);
    EXPECT_EQ(placementWarning("zoo.animal.zebra", kGiraffe), kStringIdNone);
    EXPECT_EQ(placementWarning(kGiraffe, "zoo.animal.flamingo"), STR_ZOO_INCOMPATIBLE_SPECIES);
}

// D-3622: the lion shares a pen with its own kind only: it warns of the zebra, the kangaroo and the elephant, and of a
// species that lists no groups, which the empty-groups wildcard alone would let in.
TEST_F(ZooSpeciesSharing, LionSharesWithLionsOnly)
{
    constexpr std::string_view kLion = "zoo.animal.lion";
    EXPECT_EQ(placementWarning(kLion, kLion), kStringIdNone);
    EXPECT_EQ(placementWarning(kLion, "zoo.animal.zebra"), STR_ZOO_INCOMPATIBLE_SPECIES);
    EXPECT_EQ(placementWarning("zoo.animal.zebra", kLion), STR_ZOO_INCOMPATIBLE_SPECIES);
    EXPECT_EQ(placementWarning(kLion, "zoo.animal.elephant"), STR_ZOO_INCOMPATIBLE_SPECIES);
    EXPECT_EQ(placementWarning(kLion, "zoo.animal.red_kangaroo"), STR_ZOO_INCOMPATIBLE_SPECIES);
}

// D-3656 (revised): the tiger carries a tag of its own. Sharing the lion's `big_cat` would have let the two mix, because an
// exclusive species still shares with any species that lists its tag (D-3641). Neither goes in the other's pen.
TEST_F(ZooSpeciesSharing, TigerAndLionNeverShareAPenEitherWayRound)
{
    constexpr std::string_view kTiger = "zoo.animal.tiger";
    constexpr std::string_view kLion = "zoo.animal.lion";
    EXPECT_EQ(placementWarning(kTiger, kLion), STR_ZOO_INCOMPATIBLE_SPECIES);
    EXPECT_EQ(placementWarning(kLion, kTiger), STR_ZOO_INCOMPATIBLE_SPECIES);
    EXPECT_EQ(placementWarning(kTiger, kTiger), kStringIdNone) << "but tigers share with tigers";
    EXPECT_EQ(placementWarning(kTiger, "zoo.animal.zebra"), STR_ZOO_INCOMPATIBLE_SPECIES);
    EXPECT_EQ(placementWarning("zoo.animal.zebra", kTiger), STR_ZOO_INCOMPATIBLE_SPECIES);
}

TEST_F(ZooSpeciesSharing, LionRefusesAnUngroupedSpecies)
{
    buildPen();
    const auto lion = loadSpeciesObject("zoo.animal.lion");
    ASSERT_NE(lion, kObjectEntryIndexNull);
    const HabitatPreferences ungrouped{};
    const auto& habitat = context->GetObjectManager().GetLoadedObject<AnimalObject>(lion)->getSpecies().habitat;
    EXPECT_TRUE(habitat.exclusive) << "its own tag does not stop a species with no groups, only `exclusive` does";
    EXPECT_FALSE(AreCompatible(habitat, ungrouped));
    EXPECT_FALSE(AreCompatible(ungrouped, habitat));
}

// D-3628: no trough object is added for the elephant; shallow pen water meets its water need. A bare pen leaves the
// need unmet, and one shallow pond tile meets it in full. D-3651: the elephant swims, so it drinks by the swimmer
// rule (D-3610, Animal.cpp NearestDrinkPoint): standing in the pond on the flooded tile, not from a bank spot beside it
// as it did while it was dry.
class ZooElephantWater : public ZooExhibitFixture
{
protected:
    static constexpr TileCoordsXY kPond{ 6, 6 };
    static constexpr uint32_t kMaxTicksToDrink = 4800; // several crossings of the 6x5 exhibit at the elephant's gait

    Zoo::EnclosureId pen = Zoo::EnclosureId::GetNull();
    EntityId elephantId = EntityId::GetNull();

    void elephantInAPenWith(bool pond)
    {
        Zoo::ScriptedParkBuilder builder(gameState(), *context);
        StartPark(builder);
        if (pond)
            builder.pond(kPond);
        builder.fenceRect(kExhibitMin, kExhibitMax, kSteelFenceId);
        const auto built = builder.finish();
        ASSERT_TRUE(built.success) << built.error;
        loadSpecies();
        const auto elephant = loadSpeciesObject("zoo.animal.elephant");
        ASSERT_NE(elephant, kObjectEntryIndexNull);
        pen = encloseAround({ 5, 5 });
        ASSERT_FALSE(pen.IsNull());
        const auto* spawned = spawnAnimal({ 5, 5 }, pen, elephant);
        ASSERT_NE(spawned, nullptr);
        elephantId = spawned->id;
        tick(1);
    }

    Animal& elephant()
    {
        return *gameState().entities.getEntity<Animal>(elephantId);
    }

    uint8_t waterScoreOfAPenWith(bool pond)
    {
        elephantInAPenWith(pond);
        if (elephantId.IsNull())
            return 0;
        const auto* targets = GetZooState(gameState()).findWelfareTargets(pen, elephant().speciesIndex);
        EXPECT_NE(targets, nullptr);
        return targets == nullptr ? uint8_t{ 0 } : targets->habitat.water;
    }
};

TEST_F(ZooElephantWater, AThirstyElephantDrinksStandingInThePond)
{
    elephantInAPenWith(true);
    ASSERT_FALSE(elephantId.IsNull());
    elephant().thirst = 0;
    for (uint32_t i = 0; i < kMaxTicksToDrink && elephant().state != AnimalState::drinking; i++)
    {
        elephant().fullness = Animal::kMaxNeed;
        tick(1);
    }
    ASSERT_EQ(elephant().state, AnimalState::drinking) << "it reached its drink point";
    EXPECT_EQ(TileCoordsXY(CoordsXY{ elephant().x, elephant().y }), kPond) << "in the pond: a swimmer drinks on the flooded tile";
}

TEST_F(ZooElephantWater, ABarePenLeavesTheNeedUnmet)
{
    EXPECT_EQ(waterScoreOfAPenWith(false), 0) << "no water and no trough";
}

TEST_F(ZooElephantWater, ShallowPenWaterMeetsTheNeed)
{
    EXPECT_EQ(waterScoreOfAPenWith(true), 255) << "one shallow pond tile, no trough";
}

INSTANTIATE_TEST_SUITE_P(Pair, ZooSpeciesScenarioPair, testing::ValuesIn(kPair), CaseName);

// D-3656: the rhino mixes with the zebra, giraffe and meerkat through african_savanna; the gorilla has a tag of its own
// and, not being exclusive, mixes with anyone who lists no groups: but every committed species lists one, so it is alone.
TEST_F(ZooSpeciesSharing, WhiteRhinoSharesTheSavannaButNotTheFlamingoOrTheBigCats)
{
    constexpr std::string_view kRhino = "zoo.animal.white_rhino";
    for (const std::string_view mate : std::array<std::string_view, 4>{ "zoo.animal.zebra", "zoo.animal.giraffe", "zoo.animal.meerkat", kRhino })
    {
        SCOPED_TRACE(std::string(mate));
        EXPECT_EQ(placementWarning(kRhino, mate), kStringIdNone);
        EXPECT_EQ(placementWarning(mate, kRhino), kStringIdNone);
    }
    for (const std::string_view other : std::array<std::string_view, 3>{ "zoo.animal.flamingo", "zoo.animal.lion", "zoo.animal.elephant" })
    {
        SCOPED_TRACE(std::string(other));
        EXPECT_EQ(placementWarning(kRhino, other), STR_ZOO_INCOMPATIBLE_SPECIES);
        EXPECT_EQ(placementWarning(other, kRhino), STR_ZOO_INCOMPATIBLE_SPECIES);
    }
}

TEST_F(ZooSpeciesSharing, GorillaSharesWithNobodyElse)
{
    constexpr std::string_view kGorilla = "zoo.animal.gorilla";
    EXPECT_EQ(placementWarning(kGorilla, kGorilla), kStringIdNone);
    EXPECT_EQ(placementWarning(kGorilla, "zoo.animal.zebra"), STR_ZOO_INCOMPATIBLE_SPECIES);
    EXPECT_EQ(placementWarning("zoo.animal.zebra", kGorilla), STR_ZOO_INCOMPATIBLE_SPECIES);

    // Every other committed species, which the pen check above does for one: none lists the gorilla's tag.
    const auto gorilla = CommittedHabitat(kGorilla);
    EXPECT_FALSE(gorilla.exclusive) << "kept apart by its own tag, not by the exclusive flag";
    for (const auto other : kSpeciesObjectIds)
    {
        if (other == kGorilla)
            continue;
        SCOPED_TRACE(std::string(other));
        const auto habitat = CommittedHabitat(other);
        EXPECT_FALSE(habitat.compatibilityGroups.empty()) << "an ungrouped species would mix with the gorilla";
        EXPECT_FALSE(AreCompatible(gorilla, habitat));
        EXPECT_FALSE(AreCompatible(habitat, gorilla));
    }
}

// D-3656: the strictest barrier wins. The rhino (3) in a pen with the zebra (2) and the meerkat (1): behind a strength-2
// fence the zebra is kept and the rhino is not, and the placement tool refuses the rhino there however happy the housemates.
class ZooMixedBarrier : public ZooExhibitFixture
{
protected:
    static HabitatPreferences habitatOf(std::string_view id)
    {
        return CommittedHabitat(id);
    }
};

TEST_F(ZooMixedBarrier, ARhinoNeedsTheSteelThatAZebraDoesNot)
{
    constexpr uint8_t kNetStrength = 2;
    constexpr uint8_t kSteelStrength = 3;
    const auto rhino = habitatOf("zoo.animal.white_rhino");
    const auto zebra = habitatOf("zoo.animal.zebra");
    const auto meerkat = habitatOf("zoo.animal.meerkat");
    ASSERT_EQ(rhino.barrierStrength, kSteelStrength);
    ASSERT_LT(zebra.barrierStrength, rhino.barrierStrength);
    ASSERT_LT(meerkat.barrierStrength, zebra.barrierStrength);

    FakeEnclosureMapView weak(16, 16);
    weak.fenceRect({ 4, 4 }, { 8, 8 }, kNetStrength);
    const PlacementSpecies rhinoAmongZebras{ &rhino, { &zebra, &meerkat } };
    const auto refused = CheckAnimalPlacement(weak, { 5, 5 }, {}, rhinoAmongZebras);
    EXPECT_FALSE(refused.enclosed);
    EXPECT_EQ(refused.error, STR_ZOO_FENCE_TOO_WEAK);
    const PlacementSpecies zebraAmongRhinos{ &zebra, { &rhino } };
    EXPECT_TRUE(CheckAnimalPlacement(weak, { 5, 5 }, {}, zebraAmongRhinos).enclosed);

    FakeEnclosureMapView strong(16, 16);
    strong.fenceRect({ 4, 4 }, { 8, 8 }, kSteelStrength);
    EXPECT_TRUE(CheckAnimalPlacement(strong, { 5, 5 }, {}, rhinoAmongZebras).enclosed);

    // And an animal already behind the weak fence is unhoused if it is the rhino, kept if it is the zebra or the meerkat.
    EnclosureRegistry registry;
    const std::vector<Occupant> occupants(3, Occupant{ EnclosureId::GetNull(), { 5, 5 } });
    const auto assignment = registry.recompute(weak, occupants);
    const std::vector<uint8_t> strengths{ rhino.barrierStrength, zebra.barrierStrength, meerkat.barrierStrength };
    const auto housed = UnhouseWhereBarriersAreTooWeak(weak, registry, assignment, strengths);
    EXPECT_TRUE(housed[0].IsNull());
    EXPECT_EQ(housed[1], assignment[1]);
    EXPECT_EQ(housed[2], assignment[2]);
}

// Round 2 pair 3 (D-3654..D-3658): the hippopotamus and the Nile crocodile, the pool species that live in a water exhibit
// (placement and refusal are ZooExhibitPlacement, the pens ZooSpeciesScenario, the pool swim ZooPoolSwimmer).
namespace
{
    struct PoolSpecies
    {
        std::string_view name; // the gtest case name
        std::string_view id;
        std::string_view tag; // the one compatibility group it carries
        // D-3655, in raw money64 (a tenth of a pound).
        money64 price;
        uint8_t appeal;
        money64 feedCost;
        uint8_t space;
        uint8_t groupMin;
        uint8_t groupMax;
        uint8_t minDeepTiles;
        uint8_t landShareMin;
        uint8_t landShareMax;
        std::string_view preferredSurface;
    };

    constexpr PoolSpecies kPoolSpecies[] = {
        { "Hippo", "zoo.animal.hippo", "african_river", 24000, 78, 48, 12, 2, 6, 4, 25, 50, "rct2.terrain_surface.grass" },
        { "NileCrocodile", "zoo.animal.nile_crocodile", "crocodilian", 16000, 72, 30, 6, 1, 4, 3, 30, 60,
          "rct2.terrain_surface.sand" },
    };

    std::string PoolCaseName(const testing::TestParamInfo<PoolSpecies>& info)
    {
        return std::string(info.param.name);
    }
} // namespace

class ZooPoolSpecies : public ZooExhibitFixture, public testing::WithParamInterface<PoolSpecies>
{
protected:
    ObjectEntryIndex species = kObjectEntryIndexNull;

    void load()
    {
        species = loadSpeciesObject(GetParam().id);
        ASSERT_NE(species, kObjectEntryIndexNull);
    }

    const AnimalSpecies& data()
    {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(species)->getSpecies();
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

    // The placement check for `newcomer` in the water exhibit holding one `resident`: a warning for a species that can
    // live in a water exhibit, an error for one that cannot (a capybara, a tortoise, an elephant).
    PlacementCheck checkFor(std::string_view newcomer, std::string_view resident)
    {
        buildWaterExhibit();
        const auto residentIndex = loadSpeciesObject(resident);
        const auto newcomerIndex = loadSpeciesObject(newcomer);
        EXPECT_NE(residentIndex, kObjectEntryIndexNull);
        EXPECT_NE(newcomerIndex, kObjectEntryIndexNull);
        const auto pen = encloseAround({ 4, 4 });
        EXPECT_FALSE(pen.IsNull());
        EXPECT_NE(spawnAnimal({ 4, 4 }, pen, residentIndex), nullptr);
        tick(1);
        const SpeciesLookup lookup = [this](ObjectEntryIndex index) {
            return context->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        };
        const auto residents = SpeciesPlacementAt(GetZooState(gameState()), { 4, 4 }, newcomerIndex, lookup);
        EXPECT_EQ(residents.residents.size(), 1u);
        return CheckAnimalPlacement(EnclosureMapView{}, { 4, 4 }, {}, residents);
    }

    StringId warningFor(std::string_view newcomer, std::string_view resident)
    {
        return checkFor(newcomer, resident).warning;
    }

    bool livesInAWaterExhibit(std::string_view id)
    {
        const auto index = loadSpeciesObject(id);
        EXPECT_NE(index, kObjectEntryIndexNull) << id;
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(index)->getSpecies().habitat.acceptsKind(
            ExhibitKind::water);
    }
};

TEST_P(ZooPoolSpecies, CarriesTheRealValues)
{
    load();
    const auto& s = data();
    EXPECT_EQ(s.price, GetParam().price);
    EXPECT_EQ(s.appeal, GetParam().appeal);
    EXPECT_EQ(s.feedCostPerRation, GetParam().feedCost);
    EXPECT_EQ(s.spacePerAnimal, GetParam().space);
    EXPECT_EQ(s.habitat.barrierStrength, 3) << "steel, the strongest";
    EXPECT_EQ(s.habitat.groupMin, GetParam().groupMin);
    EXPECT_EQ(s.habitat.groupMax, GetParam().groupMax);
    EXPECT_TRUE(s.habitat.exclusive);
    EXPECT_EQ(s.habitat.preferredSurface, GetParam().preferredSurface);
    EXPECT_EQ(s.habitat.compatibilityGroups, std::vector<std::string>{ std::string(GetParam().tag) });
    EXPECT_EQ(s.habitat.exhibitKinds, std::vector<ExhibitKind>{ ExhibitKind::water });
    ASSERT_TRUE(s.habitat.water.has_value());
    EXPECT_EQ(s.habitat.water->minDeepTiles, GetParam().minDeepTiles);
    EXPECT_EQ(s.habitat.water->landShareMin, GetParam().landShareMin);
    EXPECT_EQ(s.habitat.water->landShareMax, GetParam().landShareMax);
    EXPECT_EQ(s.waterAccess(), WaterAccess::swim);
}

// Both are exclusive: each shares with its own kind only. Neither carries the other's tag, and neither shares with a
// species that lists no group (the empty-groups wildcard an exclusive species refuses).
TEST_P(ZooPoolSpecies, SharesAnExhibitWithItsOwnKindAndNothingElse)
{
    const auto id = GetParam().id;
    EXPECT_EQ(warningFor(id, id), kStringIdNone);
    for (const auto other : { "zoo.animal.hippo", "zoo.animal.nile_crocodile", "zoo.animal.polar_bear", "zoo.animal.otter",
                              "zoo.animal.humboldt_penguin", "zoo.animal.capybara", "zoo.animal.giant_tortoise",
                              "zoo.animal.elephant" })
    {
        if (other == id)
            continue;
        EXPECT_EQ(warningFor(id, other), STR_ZOO_INCOMPATIBLE_SPECIES) << id << " in " << other << "'s exhibit";
        if (livesInAWaterExhibit(other))
            EXPECT_EQ(warningFor(other, id), STR_ZOO_INCOMPATIBLE_SPECIES) << other << " in " << id << "'s exhibit";
        else
            EXPECT_NE(checkFor(other, id).error, kStringIdNone) << other << " cannot enter a water exhibit at all";
    }
}

// A pair breeds in a pool exhibit and the young are born where the mother stands: on the bank or in the water, inside
// the exhibit either way. A newborn needs room (Lifecycle.cpp, PenCapacity = tiles / spacePerAnimal), so the square exhibit
// is sized from the species: a pair and its least litter at `spacePerAnimal` tiles each, plus a tile of margin on the side.
// The shared 30-tile exhibit holds two hippos (12 each) and no calf.
TEST_P(ZooPoolSpecies, ABreedingPairProducesABirthInTheWaterExhibit)
{
    load();
    const auto& life = *data().lifecycle;
    const auto tilesNeeded = static_cast<int32_t>(data().spacePerAnimal) * (2 + life.litterMin);
    const auto side = static_cast<int32_t>(std::ceil(std::sqrt(static_cast<double>(tilesNeeded)))) + 1;
    const TileCoordsXY exhibitMax{ kExhibitMin.x + side - 1, kExhibitMin.y + side - 1 };
    Zoo::ScriptedParkBuilder builder(gameState(), *context);
    StartPark(builder);
    for (int32_t y = kExhibitMin.y + 1; y < exhibitMax.y; y++)
        for (int32_t x = kExhibitMin.x + 1; x < exhibitMax.x; x++)
            builder.pool({ x, y }, 2);
    builder.exhibitRect(kExhibitMin, exhibitMax, kSteelFenceId, kGlassWallId, kPathSide);
    const auto built = builder.finish();
    ASSERT_TRUE(built.success) << built.error;
    loadSpecies();
    load();
    ASSERT_NE(place(kExhibitMin, AnimalSex::male), nullptr);
    auto* mother = place(exhibitMax, AnimalSex::female);
    ASSERT_NE(mother, nullptr);
    mother->litter = life.litterMin;
    mother->pregnancyDays = static_cast<uint16_t>(life.gestationDays - 1);
    const auto motherId = mother->id;
    const auto pen = encloseAround(kExhibitMin);
    ASSERT_FALSE(pen.IsNull());

    std::vector<EntityId> young;
    for (uint32_t t = 0; t < kMaxTicksToBirth && young.empty(); t++)
    {
        for (auto* animal : EntityList<Animal>())
        {
            animal->fullness = animal->thirst = animal->space = animal->enrichment = Animal::kMaxNeed;
            animal->health = animal->habitat = animal->social = animal->welfare = Animal::kMaxNeed;
        }
        gameStateUpdateLogic();
        clearDung();
        for (auto* animal : EntityList<Animal>())
            if (animal->ageDays == 0 && animal->lifespanDays > 0)
                young.push_back(animal->id);
    }
    ASSERT_EQ(young.size(), life.litterMin) << "no birth in the exhibit";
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

INSTANTIATE_TEST_SUITE_P(Round2Pair3, ZooPoolSpecies, testing::ValuesIn(kPoolSpecies), PoolCaseName);
