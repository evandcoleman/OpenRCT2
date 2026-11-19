/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M19 step 9: how far a hanging car sits below its track element (D-2906). The numbers are read off the running
// vehicle, never assumed: the vehicle entity's z against the base z of the element it is on.

#include "ZooRideFixture.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/TrackElement.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

#include <set>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint32_t kTicks = 1500;
}

class ZooHangingDrop : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject("rct2.ride.mono1") == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
        seed();
    }
};

// The vehicle origin sits a fixed height above the flat element it is on, per ride type. The capture tour measured the
// car's lowest pixel against that origin (smono 42 below it, chairlift 31) to get HangingDropZ: 42 - 32 = 10 and
// 31 - 28 = 3. If a car's origin moves, the drops are stale and this fails.
TEST_F(ZooHangingDrop, VehicleOriginSitsAFixedHeightAboveTheTrackBase)
{
    struct Case
    {
        RideThroughRide ride;
        int32_t originAboveBase;
    };
    for (const auto& [kind, expected] : { Case{ RideThroughRide::monorail, 8 }, Case{ RideThroughRide::suspendedMonorail, 32 },
                                          Case{ RideThroughRide::chairlift, 28 } })
    {
        const auto object = RideObjectOf(kind);
        if (context->GetObjectRepository().FindObject(object) == nullptr)
            continue;
        ScriptedParkBuilder builder(gameState(), *context);
        auto result = BuildRideThrough(builder, RideThroughPen::grassUnderTrack, 6, kind).finish();
        ASSERT_TRUE(result.success) << object << ": " << result.error;
        const auto rideId = result.rides.front();
        std::set<int32_t> deltas; // vehicle z - flat element base z, over the run
        for (uint32_t t = 0; t < kTicks; t++)
        {
            tick(1);
            for (const auto* vehicle : EntityList<Vehicle>())
            {
                const TileCoordsXY tile{ CoordsXY{ vehicle->x, vehicle->y } };
                for (const auto* track : TileElementsView<TrackElement>(tile))
                    if (track->getRideIndex() == rideId && track->getTrackType() == TrackElemType::flat)
                        deltas.insert(vehicle->z - track->getBaseZ());
            }
        }
        EXPECT_EQ(deltas, std::set<int32_t>{ expected }) << object;
    }
}
