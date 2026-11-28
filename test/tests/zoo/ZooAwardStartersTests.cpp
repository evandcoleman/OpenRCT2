/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTestFixture.h"

#include <openrct2/GameState.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideManager.hpp>
#include <openrct2/zoo/awards/ZooAwards.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>

#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/zoo/scenario/ScenarioPlayers.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/TankKind.h>

#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/TrackElement.h>
#include <openrct2/zoo/harness/RideThroughExhibit.h>
#include <openrct2/world/TileElementsView.h>

#include <algorithm>
#include <cstdlib>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // The rows under the south pens (slots end at y 22): free in every starter.
    constexpr int32_t kSouthBand = 24;
    constexpr int32_t kGroundZ = 14 * kCoordsZStep;

    // A tile with nothing on it but ground that the park owns.
    bool IsBare(const TileCoordsXY& tile)
    {
        if (!MapIsLocationOwned({ tile.toCoordsXY(), 0 }))
            return false;
        size_t elements = 0;
        for ([[maybe_unused]] const auto* element : TileElementsView<TileElement>(tile))
            elements++;
        return elements == 1;
    }

    // The north-west tile of the `skip`th bare `width` x `depth` block in the south half.
    std::optional<TileCoordsXY> FindBareRect(int32_t width, int32_t depth, size_t skip)
    {
        for (int32_t y = kSouthBand; y + depth <= 31; y++)
        {
            for (int32_t x = 2; x + width <= 30; x++)
            {
                bool bare = true;
                for (int32_t dy = 0; dy < depth && bare; dy++)
                    for (int32_t dx = 0; dx < width && bare; dx++)
                        bare = IsBare({ x + dx, y + dy });
                if (bare && skip-- == 0)
                    return TileCoordsXY{ x, y };
            }
        }
        return std::nullopt;
    }

    // A 3x3 ride on a bare 3x4 block, its doors on the block's first row.
    void BuildOnBareBlock(ScriptedParkBuilder& b, std::string_view object, TrackElemType piece, size_t skip)
    {
        const auto block = FindBareRect(3, 4, skip);
        ASSERT_TRUE(block.has_value()) << "no bare block " << skip;
        b.ride(object)
            .track(piece, { block->x + 1, block->y + 2 }, 0, kGroundZ)
            .rideEntrance({ block->x, block->y })
            .rideExit({ block->x + 2, block->y })
            .openRide();
    }

    // The smallest monorail loop on a bare 13x7 block: its station runs south along the block's second column (heading
    // +x, the loop to the east), its doors on the column to the west.
    void BuildMonorailLoop(ScriptedParkBuilder& b, size_t skip)
    {
        const auto block = FindBareRect(13, 7, skip);
        ASSERT_TRUE(block.has_value()) << "no bare loop block " << skip;
        const TileCoordsXY station{ block->x + 1, block->y + 2 };
        b.ride("rct2.ride.mono1")
            .trackRun(MonorailLoopPieces(0, 0), station, 1, kGroundZ)
            .rideEntrance({ station.x - 1, station.y })
            .rideExit({ station.x - 1, station.y + 2 })
            .openRide();
    }

    ScenarioPlayer GentleExtras()
    {
        return { Step("build the gentle rides", [](ScriptedParkBuilder& b) {
            const std::array<std::string_view, 2> rides{ "rct2.ride.mgr1", "rct2.ride.mono1" };
            b.researchRides(rides, {});
            BuildOnBareBlock(b, "rct2.ride.mgr1", TrackElemType::flatTrack3x3, 0);
            BuildMonorailLoop(b, 0);
        }) };
    }

    // A test-only grant: a player who has saved up for what the award asks (the cost is not what is under test).
    void Fund(ScriptedParkBuilder& b, money64 amount)
    {
        const auto& park = getGameState().park;
        b.finances(park.cash + amount, park.bankLoan, park.maxBankLoan);
    }

    constexpr std::string_view kHatchWall = "zoo.wall.encounter_kiosk";

    // A hatch on the first view edge of the first pen that is not its gate: the pen's keepers serve guests there.
    ScenarioPlayer EncounterExtras()
    {
        return { Step("fit a hatch", [](ScriptedParkBuilder& b) {
            const auto& zoo = GetZooState(getGameState());
            for (const auto& pen : zoo.enclosures.all())
            {
                for (const auto& viewEdge : pen.viewEdges)
                {
                    if (std::find(pen.gates.begin(), pen.gates.end(), viewEdge) != pen.gates.end())
                        continue;
                    const auto penTile = TileCoordsXY{ viewEdge.pathTile.x + CoordsDirectionDelta[viewEdge.edge].x / kCoordsXYStep,
                                                        viewEdge.pathTile.y + CoordsDirectionDelta[viewEdge.edge].y / kCoordsXYStep };
                    const Direction towardPath = (viewEdge.edge + 2) & 3;
                    // The hatch group is research-gated and no starter researches it; the cheat lasts one placement.
                    auto& cheats = getGameState().cheats;
                    cheats.ignoreResearchStatus = true;
                    b.removeFence(penTile, towardPath).fence(penTile, towardPath, kHatchWall);
                    cheats.ignoreResearchStatus = false;
                    return;
                }
            }
        }) };
    }

    constexpr std::string_view kAquariumRide = "zoo.ride.aquarium";
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    constexpr std::string_view kMoonJelly = "zoo.animal.moon_jelly";

    // Fernley's kept slot for the building (the starter's own player builds the same one later and finds it there).
    ScenarioPlayer AquariumExtras()
    {
        return { Step("build the aquarium", [](ScriptedParkBuilder& b) {
            Fund(b, 2000.00_GBP);
            const std::array<std::string_view, 1> ride{ kAquariumRide };
            const std::array<std::string_view, 2> fish{ kClownfish, kMoonJelly };
            b.researchRides(ride, {}).researchAnimals(fish, {});
            b.ride(kAquariumRide)
                .track(TrackElemType::flatTrack3x3, { 21, 19 }, 0, kGroundZ)
                .rideEntrance({ 20, 17 })
                .rideExit({ 22, 17 })
                .openRide()
                .aquariumTank(DisplayKind::reef)
                .stockTank(0, kClownfish, 4)
                .aquariumTank(DisplayKind::jellyfish)
                .stockTank(1, kMoonJelly, 3);
        }) };
    }
} // namespace

// Where each new award (D-3549) is earned: a competent player in one starter, in the scenario's own player plus
// whatever the award needs that no starter's player builds (rides, an aquarium, an encounter hatch; those extras are
// funded or unlocked by the test only). Seeds 1..3 earn each of them (DECISIONS D-3549); one seed keeps the suite fast.
struct StarterCase
{
    const char* name;
    AwardType award;
    std::string_view starter;
    ScenarioPlayer (*extras)();
    uint32_t days;
};

class ZooAwardStarters : public ZooTestFixture, public ::testing::WithParamInterface<StarterCase>
{
};

TEST_P(ZooAwardStarters, EachNewAwardEarnedInAStarter)
{
    const auto& wanted = GetParam();
    const auto* scenario = FindStarterScenario(wanted.starter);
    ASSERT_NE(scenario, nullptr);

    ZooSimConfig config;
    config.source = std::string(ZOO_SOURCE_DATA_DIR) + "/scenarios/" + std::string(wanted.starter) + ".park";
    config.asScenario = true;
    config.days = wanted.days;
    config.seed = 1;
    config.player = scenario->player();
    if (wanted.extras != nullptr)
    {
        // Prepended: a repeating step in the starter's own player blocks the steps after it.
        const auto more = wanted.extras();
        config.player.insert(config.player.begin(), more.begin(), more.end());
    }
    bool earned = false;
    config.traceSink = [&](GameState_t& gs) {
        for (const auto& award : gs.park.currentAwards)
            earned = earned || award.type == wanted.award;
    };
    const auto result = RunZooSim(*context, config);
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_TRUE(earned) << "award " << static_cast<int>(wanted.award) << " not granted in " << wanted.starter << " within "
                        << wanted.days << " days";
}

INSTANTIATE_TEST_SUITE_P(
    NewAwards, ZooAwardStarters,
    ::testing::Values(
        StarterCase{ "BestBreedingProgramme", ZooAwardId::kBestBreedingProgramme, "harebell-heights", nullptr, 120 },
        StarterCase{ "BestAquarium", ZooAwardId::kBestAquarium, "fernley", AquariumExtras, 120 },
        StarterCase{ "BestAnimalEncounters", ZooAwardId::kBestAnimalEncounters, "duckweed-common", EncounterExtras, 150 },
        StarterCase{ "BestWalkThroughExhibits", ZooAwardId::kBestWalkThroughExhibits, "harebell-heights", nullptr, 520 },
        StarterCase{ "BestGentleRides", ZooAwardId::kBestGentleRides, "harebell-heights", GentleExtras, 90 }),
    [](const auto& info) { return std::string(info.param.name); });
