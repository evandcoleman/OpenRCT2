/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M20 step 2 (D-3001, D-3004): the zoo's own guest-service stalls. Each committed zoo.ride.* object carries the image
// table the shop or facility paint code indexes (RideObject.cpp: three preview slots, then the car images; Shop.cpp
// draws base + direction, Facility.cpp base + ((direction + 2) & 3) plus a door overlay at + 4 for direction 2 and
// + 5 for direction 1), sells its items, files under Shops & stalls and has open art, so an open-mode zoo builds it
// (D-2808). The data is the committed object.json, read headless with no images loaded.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <openrct2/core/Json.hpp>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/RideObject.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/ride/ShopItem.h>
#include <openrct2/zoo/rides/ZooRideSet.h>

#include <filesystem>
#include <gtest/gtest.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    struct StallSpec
    {
        std::string_view id;
        ride_type_t type;
        std::vector<ShopItem> sells;
        size_t images; // 3 previews + 4 directions, + 2 door overlays for a facility
    };

    constexpr size_t kShopImages = 3 + 4;
    constexpr size_t kFacilityImages = 3 + 4 + 2;

    const std::vector<StallSpec>& Stalls()
    {
        static const std::vector<StallSpec> kStalls = {
            { "zoo.ride.food_stall", RIDE_TYPE_FOOD_STALL, { ShopItem::burger, ShopItem::chips }, kShopImages },
            { "zoo.ride.drink_stall", RIDE_TYPE_DRINK_STALL, { ShopItem::drink }, kShopImages },
            { "zoo.ride.toilets", RIDE_TYPE_TOILETS, {}, kFacilityImages },
            { "zoo.ride.info_kiosk", RIDE_TYPE_INFORMATION_KIOSK, { ShopItem::map, ShopItem::umbrella }, kShopImages },
            { "zoo.ride.first_aid", RIDE_TYPE_FIRST_AID, {}, kFacilityImages },
            { "zoo.ride.gift_shop", RIDE_TYPE_SHOP, { ShopItem::toy, ShopItem::tShirt }, kShopImages },
        };
        return kStalls;
    }
} // namespace

// The object factory needs a game context (strings, the object repository), so these run in the zoo fixture.
class ZooStallObject : public ZooTestFixture
{
};

TEST_F(ZooStallObject, EachStallHasTheImageTableItsPaintCodeIndexes)
{
    for (const auto& stall : Stalls())
    {
        SCOPED_TRACE(std::string(stall.id));
        ASSERT_TRUE(std::filesystem::exists(CommittedObjectJsonPath(stall.id))) << "not committed";
        const auto json = Json::ReadFromFile(CommittedObjectJsonPath(stall.id));
        ASSERT_TRUE(json.is_object());
        ASSERT_TRUE(json["images"].is_array());
        EXPECT_EQ(json["images"].size(), stall.images);
        for (const auto& image : json["images"])
        {
            ASSERT_TRUE(image.is_object()) << "an open stall lists its own PNGs, never a $RCT2 range";
            EXPECT_TRUE(image.contains("path"));
        }
        // The new-ride window draws preview slot 0 at the list cell's corner (NewRide.cpp): a 112 x 112 raw image.
        const auto& preview = json["images"][0];
        EXPECT_EQ(preview.value("x", -1), 0);
        EXPECT_EQ(preview.value("y", -1), 0);
        EXPECT_EQ(preview.value("format", std::string()), "raw");
    }
}

TEST_F(ZooStallObject, EachStallIsTheRightTypeSellsItsItemsAndHasOpenArt)
{
    for (const auto& stall : Stalls())
    {
        SCOPED_TRACE(std::string(stall.id));
        ASSERT_TRUE(std::filesystem::exists(CommittedObjectJsonPath(stall.id))) << "not committed";
        const auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(stall.id), false);
        ASSERT_NE(object, nullptr);
        const auto* ride = static_cast<const RideObject*>(object.get());
        const auto& entry = ride->GetEntry();
        EXPECT_EQ(entry.ride_type[0], stall.type);
        EXPECT_EQ(GetRideTypeDescriptor(stall.type).GetResearchCategory(), ResearchCategory::shop);
        for (size_t i = 0; i < std::size(entry.shop_item); i++)
        {
            const auto expected = i < stall.sells.size() ? stall.sells[i] : ShopItem::none;
            EXPECT_EQ(entry.shop_item[i], expected) << "slot " << i;
        }
        EXPECT_TRUE(Zoo::HasOpenArt(*object));
        EXPECT_TRUE(Zoo::IsZooRideAllowed(stall.type, true, Zoo::HasOpenArt(*object)));
    }
}
