/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M22 step 4 (D-3206): the zoo's own ride objects. Each committed zoo.ride.* ride carries the image table its paint code
// indexes, is the ride type it replaces, has open art, and is allowed in open mode exactly when its ride type's track
// art is open (OpenTrackSet). The data is the committed object.json, read headless with no images loaded.
//
// The carousel (MerryGoRound.cpp): 3 preview slots, then 32 rotation frames (base + (rotationOffset & 31)) and 68 rider
// frames (base + 32 + ((riderOffset + rotationOffset) % 128 - 13), drawn only below 68). The monorail (M22b, D-3209): 3
// preview slots, then 104 images for each of its three cars (middle, front cab, rear cab): flat 32 yaws, gentle slopes
// 4 + 4, steep-gentle 32 + 32 (RideObject.cpp:295-329). The miniature railway joins this table in M22c.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/RideObject.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/zoo/rides/OpenTrackSet.h>
#include <openrct2/zoo/rides/ZooRideSet.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr size_t kPreviewSlots = 3;
    constexpr size_t kCarouselRotationFrames = 32;
    constexpr size_t kCarouselRiderFrames = 68;
    constexpr size_t kVehicleImagesPerCar = 32 + 8 + 64;
    constexpr size_t kMonorailCars = 3;

    struct RideSpec
    {
        std::string_view id;
        ride_type_t type;
        size_t images;
    };

    const std::vector<RideSpec>& Rides()
    {
        static const std::vector<RideSpec> kRides = {
            { "zoo.ride.carousel", RIDE_TYPE_MERRY_GO_ROUND, kPreviewSlots + kCarouselRotationFrames + kCarouselRiderFrames },
            { "zoo.ride.monorail", RIDE_TYPE_MONORAIL, kPreviewSlots + kMonorailCars * kVehicleImagesPerCar },
        };
        return kRides;
    }
} // namespace

class ZooRideObject : public ZooTestFixture
{
};

TEST_F(ZooRideObject, EachRideHasTheImageTableItsPaintCodeIndexes)
{
    for (const auto& ride : Rides())
    {
        SCOPED_TRACE(std::string(ride.id));
        ASSERT_TRUE(std::filesystem::exists(CommittedObjectJsonPath(ride.id))) << "not committed";
        const auto json = Json::ReadFromFile(CommittedObjectJsonPath(ride.id));
        ASSERT_TRUE(json["images"].is_array());
        EXPECT_EQ(json["images"].size(), ride.images);
        for (const auto& image : json["images"])
        {
            ASSERT_TRUE(image.is_object()) << "an open ride lists its own PNGs, never a $RCT2 range";
            EXPECT_TRUE(image.contains("path"));
        }
        // The new-ride window draws preview slot 0 at the list cell's corner (NewRide.cpp): a raw image at (0, 0).
        const auto& preview = json["images"][0];
        EXPECT_EQ(preview.value("x", -1), 0);
        EXPECT_EQ(preview.value("y", -1), 0);
        EXPECT_EQ(preview.value("format", std::string()), "raw");
    }
}

TEST_F(ZooRideObject, EachRideIsItsTypeHasOpenArtAndIsAllowedOnlyWhenItsTrackIsOpen)
{
    for (const auto& ride : Rides())
    {
        SCOPED_TRACE(std::string(ride.id));
        ASSERT_TRUE(std::filesystem::exists(CommittedObjectJsonPath(ride.id))) << "not committed";
        const auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(ride.id), false);
        ASSERT_NE(object, nullptr);
        const auto& entry = static_cast<const RideObject*>(object.get())->GetEntry();
        EXPECT_EQ(entry.ride_type[0], ride.type);
        EXPECT_TRUE(Zoo::HasOpenArt(*object));
        EXPECT_EQ(Zoo::IsZooRideAllowed(ride.type, true, Zoo::HasOpenArt(*object)), Zoo::IsOpenTrackRideType(ride.type));
        EXPECT_TRUE(Zoo::IsZooRideAllowed(ride.type, false, Zoo::HasOpenArt(*object)));
    }
}

// The carousel keeps the numbers of the ride it replaces (D-3206): seats, spacing, mass, rotation frames, loading
// waypoints and the flat-ride car count are RCT2's merry-go-round's, so capacity, ratings and balance are unchanged.
TEST_F(ZooRideObject, TheCarouselKeepsTheMerryGoRoundNumbers)
{
    const auto* original = context->GetObjectRepository().FindObject("rct2.ride.mgr1");
    if (original == nullptr)
        GTEST_SKIP() << "rct2.ride.mgr1 is not installed";
    const auto path = CommittedObjectJsonPath("zoo.ride.carousel");
    ASSERT_TRUE(std::filesystem::exists(path)) << "not committed";
    const auto zoo = ObjectFactory::CreateObjectFromJsonFile(path, false);
    const auto rct2 = ObjectFactory::CreateObjectFromJsonFile(std::string(original->Path), false);
    ASSERT_NE(zoo, nullptr);
    ASSERT_NE(rct2, nullptr);
    const auto& ours = static_cast<const RideObject*>(zoo.get())->GetEntry();
    const auto& theirs = static_cast<const RideObject*>(rct2.get())->GetEntry();
    EXPECT_EQ(ours.cars_per_flat_ride, theirs.cars_per_flat_ride);
    const auto& car = ours.Cars[0];
    const auto& base = theirs.Cars[0];
    EXPECT_EQ(car.numSeats, base.numSeats);
    EXPECT_EQ(car.spacing, base.spacing);
    EXPECT_EQ(car.carMass, base.carMass);
    EXPECT_EQ(car.tabRotationMask, base.tabRotationMask);
    EXPECT_EQ(car.drawOrder, base.drawOrder);
    EXPECT_EQ(car.guestLoadingWaypoints, base.guestLoadingWaypoints);
    EXPECT_EQ(car.guestLoadingWaypointSegments, base.guestLoadingWaypointSegments);
}
