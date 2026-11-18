/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M18 step 5: the scripted park builder places rides and shops the way a player would (every change a game action),
// and sends scripted guests to them through the guests' own pathfinding and boarding code.
//
// Ride objects come from OpenRCT2's objects package (JSON descriptors); headless with no graphics, no RCT2 image data is
// read. The tests skip when the package is missing.

#include "ZooRideFixture.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/TrackElement.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr std::string_view kBurgerBar = "rct2.ride.burgb";
    constexpr uint8_t kLandHeight = 14;
    constexpr int32_t kGroundZ = kLandHeight * kCoordsZStep;
    constexpr TileCoordsXY kStation{ 6, 20 };
} // namespace

class ZooScriptedParkBuilderRides : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kMonorail) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
        seed();
    }

    Ride* firstRide(const ScriptedParkResult& result)
    {
        return result.rides.empty() ? nullptr : GetRide(result.rides.front());
    }

    int32_t highestTrackZ()
    {
        int32_t highest = 0;
        for (int32_t y = 0; y < 32; y++)
            for (int32_t x = 0; x < 32; x++)
                for (auto* el : TileElementsView<TrackElement>(TileCoordsXY{ x, y }))
                    highest = std::max(highest, el->getBaseZ());
        return highest;
    }
};

// An elevated monorail loop is built, given an entrance and exit, opened, and its train completes a test lap.
TEST_F(ZooScriptedParkBuilderRides, ElevatedMonorailLoopOpensAndLaps)
{
    const auto pieces = MonorailLoopPieces(2, 4);
    auto result = ScriptedParkBuilder(gameState(), *context)
                      .map(32, 32)
                      .flatLand(kLandHeight)
                      .ownAll()
                      .ride(kMonorail)
                      .trackRun(pieces, kStation, kLoopDirection, kGroundZ)
                      .rideEntrance(kStation + kOutside)
                      .rideExit({ kStation.x + 2, kStation.y + kOutside.y })
                      .openRide()
                      .finish();
    ASSERT_TRUE(result.success) << result.error;
    ASSERT_EQ(result.rides.size(), 1u);
    EXPECT_EQ(highestTrackZ(), kGroundZ + kClimbZ) << "side B runs above the ground";

    auto* ride = firstRide(result);
    ASSERT_NE(ride, nullptr);
    EXPECT_EQ(ride->status, RideStatus::open);
    uint32_t ticks = 0;
    for (; ticks < 8000 && !ride->flags.has(RideFlag::tested); ticks++)
        tick(1);
    EXPECT_TRUE(ride->flags.has(RideFlag::tested)) << "a train completed its test lap within " << ticks << " ticks";
}

// A burger bar beside a path sells to the hungry guest sent to it.
TEST_F(ZooScriptedParkBuilderRides, StallSellsToTheGuestSentToIt)
{
    auto result = ScriptedParkBuilder(gameState(), *context)
                      .map(16, 16)
                      .flatLand(kLandHeight)
                      .ownAll()
                      .pathLine({ 2, 6 }, { 8, 6 })
                      .shop(kBurgerBar, { 5, 7 }, 3)
                      .boardRiders({ 2, 6 }, 1)
                      .finish();
    ASSERT_TRUE(result.success) << result.error;
    ASSERT_EQ(result.rides.size(), 1u);
    ASSERT_EQ(result.riders.size(), 1u);
    auto* stall = firstRide(result);
    ASSERT_NE(stall, nullptr);
    EXPECT_EQ(stall->status, RideStatus::open);
    for (uint32_t t = 0; t < 4000 && stall->numPrimaryItemsSold == 0; t++)
        tick(1);
    EXPECT_GT(stall->numPrimaryItemsSold, 0u);
}
