/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3792, D-3793: a layout may open with a starting crowd (`startingGuests`) and opening marketing (`marketing[]`). The
// fixture is a 32x32 park with one path from the gate, a branch, and a path island no gate reaches.

#include "LayoutReachability.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/management/Marketing.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kGuests = 40;
    constexpr int32_t kFewGuests = 10;
    constexpr TileCoordsXY kGateFront{ 4, 16 };
    constexpr TileCoordsXY kIslandTile{ 27, 3 };
    // How close to the gate counts as piled at it, and how many of a crowd may stand there.
    constexpr int32_t kNearGateTiles = 3;
    constexpr int32_t kMaxNearGateGuests = 4;

    std::string Describe(const std::vector<LayoutError>& errors)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + FormatLayoutError("starting-crowd.json", error);
        return text;
    }

    bool HasError(const std::vector<LayoutError>& errors, const std::string& path, const std::string& fragment)
    {
        return std::any_of(errors.begin(), errors.end(), [&](const LayoutError& error) {
            return error.path == path && error.message.find(fragment) != std::string::npos;
        });
    }

    using GuestKey = std::tuple<uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t>;

    // Everything about a guest the build decides, in entity order.
    std::vector<GuestKey> GuestFingerprint()
    {
        std::vector<GuestKey> keys;
        for (auto* guest : EntityList<Guest>())
            keys.emplace_back(
                guest->id.ToUnderlying(), guest->x, guest->y, guest->z, static_cast<int32_t>(guest->cashInPocket),
                guest->happiness);
        return keys;
    }

    std::vector<TileCoordsXY> GuestTiles()
    {
        std::vector<TileCoordsXY> tiles;
        for (auto* guest : EntityList<Guest>())
            tiles.push_back(TileCoordsXY(guest->getLocation()));
        return tiles;
    }

    bool HasPathElement(const TileCoordsXY& tile)
    {
        for ([[maybe_unused]] const auto* path : TileElementsView<PathElement>(tile))
            return true;
        return false;
    }
} // namespace

class ZooLayoutStartingCrowd : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        seed();
    }

    json_t fixture(std::optional<int32_t> guests = std::nullopt)
    {
        auto document = Json::ReadFromFile(std::string(ZOO_TEST_DATA_DIR) + "/layouts/starting-crowd.json");
        if (guests.has_value())
            document["startingGuests"] = *guests;
        return document;
    }

    ParsedLayout parse(const json_t& document)
    {
        return ParseLayout(document, "/layouts", [](const std::string&) -> World::MapGenerator::HeightMap {
            throw std::runtime_error("no PNG");
        });
    }

    LayoutBuildResult build(const json_t& document)
    {
        auto parsed = parse(document);
        EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed.errors);
        const auto objectErrors = CheckLayoutObjects(parsed.layout, context->GetObjectRepository());
        EXPECT_TRUE(objectErrors.empty()) << Describe(objectErrors);
        if (!parsed.errors.empty() || !objectErrors.empty())
            return {};
        return BuildLayoutPark(gameState(), *context, parsed.layout);
    }
};

TEST_F(ZooLayoutStartingCrowd, TheParkOpensWithExactlyTheRequestedGuestsAllInThePark)
{
    const auto built = build(fixture());
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    EXPECT_EQ(GuestTiles().size(), static_cast<size_t>(kGuests));
    EXPECT_EQ(gameState().park.numGuestsInPark, static_cast<uint32_t>(kGuests));
    EXPECT_EQ(gameState().park.numGuestsHeadingForPark, 0u);
    for (auto* guest : EntityList<Guest>())
        EXPECT_FALSE(guest->outsideOfPark);
}

TEST_F(ZooLayoutStartingCrowd, EveryStartingGuestStandsOnAPathTheGateReaches)
{
    const auto built = build(fixture());
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    const auto reachable = ReachableTiles(kGateFront);
    ASSERT_FALSE(reachable.contains({ kIslandTile.x, kIslandTile.y })) << "the fixture's island must be cut off";
    for (const auto& tile : GuestTiles())
    {
        EXPECT_TRUE(HasPathElement(tile)) << "a guest stands on " << tile.x << "," << tile.y << ", which has no path";
        EXPECT_TRUE(reachable.contains({ tile.x, tile.y }))
            << "a guest stands on " << tile.x << "," << tile.y << ", which the gate's path does not reach";
    }
}

TEST_F(ZooLayoutStartingCrowd, AFewGuestsSpreadOverThePathsInsteadOfPilingAtTheGate)
{
    const auto built = build(fixture(kFewGuests));
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    const auto tiles = GuestTiles();
    ASSERT_EQ(tiles.size(), static_cast<size_t>(kFewGuests));
    std::set<std::pair<int32_t, int32_t>> distinct;
    int32_t nearGate = 0;
    for (const auto& tile : tiles)
    {
        distinct.emplace(tile.x, tile.y);
        if (std::abs(tile.x - kGateFront.x) + std::abs(tile.y - kGateFront.y) <= kNearGateTiles)
            nearGate++;
    }
    EXPECT_EQ(distinct.size(), tiles.size()) << "two guests share a path tile while many are free";
    EXPECT_LE(nearGate, kMaxNearGateGuests);
}

TEST_F(ZooLayoutStartingCrowd, TwoBuildsOfTheSameLayoutAreIdentical)
{
    ASSERT_TRUE(build(fixture()).success());
    const auto first = GuestFingerprint();
    ASSERT_EQ(first.size(), static_cast<size_t>(kGuests));

    seed();
    ASSERT_TRUE(build(fixture()).success());
    EXPECT_EQ(GuestFingerprint(), first);
}

TEST_F(ZooLayoutStartingCrowd, AbsentOrZeroStartingGuestsAddsNoGuests)
{
    auto absent = fixture();
    absent.erase("startingGuests");
    ASSERT_TRUE(build(absent).success());
    EXPECT_EQ(GuestTiles().size(), 0u);

    seed();
    ASSERT_TRUE(build(fixture(0)).success());
    EXPECT_EQ(GuestTiles().size(), 0u);
}

TEST_F(ZooLayoutStartingCrowd, StartingGuestsOutOfRangeNamesItsPath)
{
    for (const int32_t good : { 0, 1, 2000 })
        EXPECT_TRUE(parse(fixture(good)).errors.empty()) << good;
    for (const int32_t bad : { -1, 2001 })
    {
        const auto parsed = parse(fixture(bad));
        EXPECT_TRUE(HasError(parsed.errors, "$.startingGuests", "expected an integer from 0 to 2000")) << bad << Describe(parsed.errors);
    }
    auto text = fixture();
    text["startingGuests"] = "many";
    EXPECT_TRUE(HasError(parse(text).errors, "$.startingGuests", "expected an integer"));
}

TEST_F(ZooLayoutStartingCrowd, AnUnknownCampaignTypeIsAParseErrorNamingItsPath)
{
    auto document = fixture();
    document["marketing"] = json_t::array({ { { "type", "park" }, { "weeks", 2 } }, { { "type", "skywriting" }, { "weeks", 2 } } });
    const auto parsed = parse(document);
    EXPECT_TRUE(HasError(parsed.errors, "$.marketing[1].type", "expected one of")) << Describe(parsed.errors);
}

TEST_F(ZooLayoutStartingCrowd, MarketingNeedingARideOrItemNamesWhatIsMissing)
{
    auto document = fixture();
    document["marketing"] = json_t::array({ { { "type", "ride" }, { "weeks", 2 }, { "ride", 0 } },
                                            { { "type", "foodOrDrinkFree" }, { "weeks", 2 } },
                                            { { "type", "park" }, { "weeks", 0 } } });
    const auto parsed = parse(document);
    EXPECT_TRUE(HasError(parsed.errors, "$.marketing[0].ride", "")) << Describe(parsed.errors);
    EXPECT_TRUE(HasError(parsed.errors, "$.marketing[1].item", "")) << Describe(parsed.errors);
    EXPECT_TRUE(HasError(parsed.errors, "$.marketing[2].weeks", "")) << Describe(parsed.errors);
}

TEST_F(ZooLayoutStartingCrowd, AMarketingEntryLeavesAnActiveCampaignPaidFromTheLayoutsCash)
{
    auto document = fixture();
    document["marketing"] = json_t::array({ { { "type", "parkEntryHalfPrice" }, { "weeks", 3 } } });
    const auto built = build(document);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    const auto* campaign = MarketingGetCampaign(ADVERTISING_CAMPAIGN_PARK_ENTRY_HALF_PRICE);
    ASSERT_NE(campaign, nullptr);
    EXPECT_EQ(campaign->weeksLeft, 3);
    const auto cost = 3 * AdvertisingCampaignPricePerWeek[ADVERTISING_CAMPAIGN_PARK_ENTRY_HALF_PRICE];
    EXPECT_EQ(gameState().park.cash, 5000.00_GBP - cost);
}

TEST_F(ZooLayoutStartingCrowd, AMarketingEntryTheCashCannotPayForFailsTheBuildAtItsPath)
{
    auto document = fixture();
    document["finances"]["cash"] = 1.0;
    document["marketing"] = json_t::array({ { { "type", "park" }, { "weeks", 6 } } });
    const auto built = build(document);
    EXPECT_FALSE(built.success());
    EXPECT_EQ(built.errorPath, "$.marketing[0]");
}

TEST_F(ZooLayoutStartingCrowd, AFoodCampaignKeepsTheItemItGivesAway)
{
    auto document = fixture();
    document["marketing"] = json_t::array({ { { "type", "foodOrDrinkFree" }, { "weeks", 1 }, { "item", "burger" } } });
    const auto built = build(document);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    const auto* campaign = MarketingGetCampaign(ADVERTISING_CAMPAIGN_FOOD_OR_DRINK_FREE);
    ASSERT_NE(campaign, nullptr);
    EXPECT_EQ(campaign->shopItemType, ShopItem::burger);
}
