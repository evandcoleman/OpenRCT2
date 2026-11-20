/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 (D-3402, D-3414): the aquarium is its own walk-in ride type, in the zoo's allow-list and so built with rides off;
// every other ride type the zoo refuses stays refused.

#include "ZooAquariumFixture.h"

#include <openrct2/ride/RideData.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/zoo/rides/ZooRideSet.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooAquariumRide : public ZooAquariumFixture
{
};

TEST_F(ZooAquariumRide, IsAWalkInFlatRideWithoutBreakdowns)
{
    const auto& rtd = GetRideTypeDescriptor(RIDE_TYPE_AQUARIUM);
    EXPECT_EQ(rtd.Name, "aquarium");
    EXPECT_EQ(rtd.Category, RideCategory::shop) << "shown with the shops and stalls (D-3414)";
    EXPECT_EQ(rtd.StartTrackPiece, TrackElemType::flatTrack3x3);
    EXPECT_TRUE(rtd.flags.has(RtdFlag::isFlatRide));
    EXPECT_TRUE(rtd.flags.has(RtdFlag::describeAsInside));
    EXPECT_TRUE(rtd.flags.has(RtdFlag::hasEntranceAndExit));
    EXPECT_TRUE(rtd.flags.has(RtdFlag::vehicleIsIntegral));
    EXPECT_FALSE(rtd.flags.has(RtdFlag::isShopOrFacility));
    EXPECT_TRUE(rtd.availableBreakdowns.isEmpty());
    EXPECT_EQ(rtd.DefaultMode, RideMode::crookedHouse);
    EXPECT_TRUE(IsZooRideType(RIDE_TYPE_AQUARIUM));
}

TEST_F(ZooAquariumRide, BuildsAndOpensInAZooParkWithRidesOff)
{
    const auto result = buildAquarium();
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_TRUE(Sim::RidesHidden(gameState())) << "the park is a zoo park with rides off";
    auto* ride = aquarium(result);
    ASSERT_NE(ride, nullptr);
    EXPECT_EQ(ride->type, RIDE_TYPE_AQUARIUM);
    EXPECT_EQ(ride->status, RideStatus::open);
    EXPECT_FALSE(ride->getStation().entrance.isNull());
    EXPECT_FALSE(ride->getStation().exit.isNull());
    EXPECT_EQ(ride->price[0], 0) << "free entry by default: guests donate (D-3413)";
}

TEST_F(ZooAquariumRide, CrookedHouseIsStillRefusedWithRidesOff)
{
    if (context->GetObjectRepository().FindObject("rct2.ride.chbuild") == nullptr)
        GTEST_SKIP() << "OpenRCT2's objects package is not installed";
    ScriptedParkBuilder builder(gameState(), *context);
    const auto result = base(builder).ride("rct2.ride.chbuild").finish();
    EXPECT_FALSE(result.success) << "the Crooked House is not a zoo ride";
}
