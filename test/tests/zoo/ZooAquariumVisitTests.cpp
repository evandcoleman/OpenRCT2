/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 (D-3403): an aquarium visit is a Crooked House cycle whose length the zoo sets; a boarded guest is hidden inside
// the building and comes back out at the exit. The Crooked House itself keeps its 600 ticks.

#include "ZooAquariumFixture.h"

#include <openrct2/entity/Guest.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/zoo/aquarium/AquariumRules.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // Ticks the ride's vehicle spends in the Crooked House operating state in one cycle: the cycle plus the tick that
    // sends it on (`current_time + 1 > cycle`).
    struct CycleWatch
    {
        uint32_t operatingTicks{};
        bool finished{};
    };
} // namespace

class ZooAquariumVisit : public ZooAquariumFixture
{
protected:
    // Runs until the ride's first operating cycle ends (or `limit` ticks), counting its operating ticks.
    CycleWatch watchCycle(Ride& ride, uint32_t limit)
    {
        CycleWatch watch;
        bool started = false;
        for (uint32_t t = 0; t < limit; t++)
        {
            tick(1);
            const auto* vehicle = gameState().entities.getEntity<Vehicle>(ride.vehicles[0]);
            if (vehicle == nullptr)
                continue;
            if (vehicle->status == Vehicle::Status::crookedHouseOperating)
            {
                started = true;
                watch.operatingTicks++;
            }
            else if (started)
            {
                watch.finished = true;
                break;
            }
        }
        return watch;
    }
};

TEST_F(ZooAquariumVisit, AnEmptyAquariumRunsTheShortestVisit)
{
    const auto result = buildAquarium(0, 1);
    ASSERT_TRUE(result.success) << result.error;
    auto* ride = aquarium(result);
    ASSERT_NE(ride, nullptr);
    const auto watch = watchCycle(*ride, 6000);
    ASSERT_TRUE(watch.finished) << "the guest boarded and the visit ran";
    EXPECT_EQ(watch.operatingTicks, VisitTicks(0, 0) + 1u);
}

TEST_F(ZooAquariumVisit, ABoardedGuestIsHiddenInsideAndLeavesByTheExit)
{
    const auto result = buildAquarium(0, 1);
    ASSERT_TRUE(result.success) << result.error;
    auto* ride = aquarium(result);
    ASSERT_NE(ride, nullptr);
    ASSERT_EQ(result.riders.size(), 1u);
    const auto guestId = result.riders.front();

    bool sawInside = false;
    bool leftByExit = false;
    for (uint32_t t = 0; t < 8000 && !leftByExit; t++)
    {
        tick(1);
        const auto* guest = gameState().entities.getEntity<Guest>(guestId);
        ASSERT_NE(guest, nullptr);
        if (guest->state == PeepState::onRide && guest->currentRide == ride->id)
        {
            sawInside = true;
            EXPECT_EQ(guest->x, kLocationNull) << "hidden inside the building at tick " << t;
        }
        if (sawInside && guest->state == PeepState::leavingRide)
        {
            leftByExit = guest->x != kLocationNull;
            if (leftByExit)
                EXPECT_EQ(TileCoordsXY(guest->getLocation()), kExit) << "reappears on the exit tile";
        }
    }
    EXPECT_TRUE(sawInside);
    EXPECT_TRUE(leftByExit);
}

TEST_F(ZooAquariumVisit, TheCrookedHouseKeepsItsSixHundredTicks)
{
    if (context->GetObjectRepository().FindObject("rct2.ride.chbuild") == nullptr)
        GTEST_SKIP() << "OpenRCT2's objects package is not installed";
    ScriptedParkBuilder builder(gameState(), *context);
    const auto result = base(builder)
                            .ridesEnabled(true)
                            .ride("rct2.ride.chbuild")
                            .track(TrackElemType::flatTrack3x3, kCentre, 0, kGroundZ)
                            .rideEntrance(kEntrance)
                            .rideExit(kExit)
                            .openRide()
                            .boardRiders(kPathFrom, 1)
                            .finish();
    ASSERT_TRUE(result.success) << result.error;
    auto* ride = aquarium(result);
    ASSERT_NE(ride, nullptr);
    const auto watch = watchCycle(*ride, 6000);
    ASSERT_TRUE(watch.finished);
    EXPECT_EQ(watch.operatingTicks, 601u);
}
