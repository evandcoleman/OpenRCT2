/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 (D-3415, D-3416, D-3437): every zoo park has the aquarium and its four species, invented unless a scenario says
// not; the starters leave them to research in the order aquarium, clownfish, moon jelly, octopus, shark. Tank species
// count as species for the objectives but not as animals, and Fernley is won only with one of them in an aquarium.

#include "ZooAquariumFixture.h"

#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/management/Research.h>
#include <openrct2/zoo/enclosure/ExhibitKind.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>
#include <openrct2/zoo/scenario/ZooObjectives.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    // After the building (D-3415).
    constexpr std::array<std::string_view, 4> kResearchOrder{ kClownfish, "zoo.animal.moon_jelly",
                                                              "zoo.animal.giant_pacific_octopus",
                                                              "zoo.animal.blacktip_reef_shark" };
    // D-3455: the starter whose goal asks for the aquarium: Fernley, beside its births (no other starter can pay for one).
    constexpr std::string_view kAquariumScenarioId = "fernley";
    // The last south slot (kPenSlots[5], kept for the building): the building on (20..22, 18..20), its doors on
    // the spine side.
    constexpr TileCoordsXY kSlotCentre{ 21, 19 };
    constexpr TileCoordsXY kSlotEntrance{ 20, 17 };
    constexpr TileCoordsXY kSlotExit{ 22, 17 };
    constexpr int32_t kStarterGroundZ = 14 * kCoordsZStep;
} // namespace

class ZooAquariumScenario : public ZooAquariumFixture
{
protected:
    ResearchItem aquariumItem()
    {
        const auto entry = loadedIndex(kAquariumObjectId);
        const auto* rideEntry = GetRideEntryByIndex(entry);
        const auto type = rideEntry == nullptr ? kRideTypeNull : rideEntry->GetFirstNonNullRideType();
        return ResearchItem(Research::EntryType::ride, entry, type, ResearchCategory::shop, 0);
    }

    // Where `item` sits in the uninvented list, nullopt when it is not there.
    std::optional<size_t> uninventedAt(const ResearchItem& item)
    {
        const auto& list = gameState().researchItemsUninvented;
        const auto it = std::ranges::find(list, item);
        return it == list.end() ? std::nullopt : std::optional<size_t>(static_cast<size_t>(it - list.begin()));
    }
};

TEST_F(ZooAquariumScenario, EveryZooParkHasTheAquariumAndItsSpeciesInvented)
{
    ScriptedParkBuilder builder(gameState(), *context);
    ASSERT_TRUE(base(builder).finish().success);

    const auto entry = loadedIndex(kAquariumObjectId);
    ASSERT_NE(entry, kObjectEntryIndexNull) << "the aquarium is not in the park";
    EXPECT_TRUE(RideEntryIsInvented(entry));
    for (const auto species : kTankSpeciesObjectIds)
    {
        const auto index = loadedIndex(species);
        ASSERT_NE(index, kObjectEntryIndexNull) << species << " is not in the park";
        EXPECT_TRUE(IsSpeciesResearched(gameState(), index)) << species;
    }
}

TEST_F(ZooAquariumScenario, StartersLeaveTheAquariumToResearchInOrder)
{
    for (const auto& scenario : StarterScenarios())
    {
        SCOPED_TRACE(std::string(scenario.id));
        const auto built = BuildStarterScenario(gameState(), *context, scenario);
        ASSERT_TRUE(built.success) << built.error;
        std::vector<ResearchItem> order{ aquariumItem() };
        for (const auto species : kResearchOrder)
            order.push_back(AnimalResearchItem(loadedIndex(species)));
        std::optional<size_t> last;
        for (const auto& item : order)
        {
            const auto at = uninventedAt(item);
            ASSERT_TRUE(at.has_value()) << "item " << item.entryIndex << " is not waiting to be researched";
            if (last.has_value())
                EXPECT_GT(*at, *last) << "out of order";
            last = at;
        }
        EXPECT_FALSE(std::ranges::any_of(gameState().researchItemsInvented, [this](const ResearchItem& item) {
            return item == aquariumItem();
        })) << "the aquarium is also invented";
    }
}

TEST_F(ZooAquariumScenario, TankSpeciesCountAsSpeciesButNotAsAnimals)
{
    build();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);

    const auto facts = CollectZooObjectiveFacts(gameState());

    EXPECT_EQ(facts.speciesHoused, 1u);
    EXPECT_EQ(facts.speciesInKind[static_cast<size_t>(ExhibitKind::tank)], 1u);
    EXPECT_EQ(facts.animals, 0u);
    EXPECT_EQ(facts.housedAnimals, 0u);
    EXPECT_EQ(facts.welfareSum, 0u);
}

TEST_F(ZooAquariumScenario, FernleyIsAProgrammeOfBirths)
{
    const auto* fernley = FindStarterScenario("fernley");
    ASSERT_NE(fernley, nullptr);
    EXPECT_EQ(fernley->objective.kind, ZooObjectiveKind::birthsBy);
    EXPECT_EQ(fernley->objective.target, 24u);
    EXPECT_EQ(fernley->objective.welfare, 18u);
    EXPECT_EQ(fernley->objective.requiredKind, ExhibitKind::tank);
}

TEST_F(ZooAquariumScenario, TheAquariumScenarioNeedsASpeciesInAnAquariumBesideItsOtherGoal)
{
    const auto* scenario = FindStarterScenario(kAquariumScenarioId);
    ASSERT_NE(scenario, nullptr);
    ASSERT_EQ(scenario->objective.requiredKind, ExhibitKind::tank);
    const auto built = BuildStarterScenario(gameState(), *context, *scenario);
    ASSERT_TRUE(built.success) << built.error;
    EXPECT_FALSE(IsZooObjectiveMet(scenario->objective, CollectZooObjectiveFacts(gameState())));

    gameState().park.cash = kTestCash;
    ScriptedParkBuilder aquarium(gameState(), *context, ScriptedParkBuilder::Mode::attach);
    const std::array<std::string_view, 1> ride{ kAquariumObjectId };
    const std::array<std::string_view, 1> fish{ kClownfish };
    const auto opened = aquarium.researchRides(ride, {})
                            .researchAnimals(fish, {})
                            .ride(kAquariumObjectId)
                            .track(TrackElemType::flatTrack3x3, kSlotCentre, 0, kStarterGroundZ)
                            .rideEntrance(kSlotEntrance)
                            .rideExit(kSlotExit)
                            .openRide()
                            .aquariumTank(DisplayKind::reef)
                            .stockTank(0, kClownfish, 4)
                            .finish();
    ASSERT_TRUE(opened.success) << opened.error;

    // The tank counts, and the births are the rest of the goal: with them met, the tank decides it.
    auto facts = CollectZooObjectiveFacts(gameState());
    EXPECT_EQ(facts.speciesInKind[static_cast<size_t>(ExhibitKind::tank)], 1u);
    facts.births = scenario->objective.target;
    facts.housedAnimals = scenario->objective.welfare;
    EXPECT_TRUE(IsZooObjectiveMet(scenario->objective, facts));
}
