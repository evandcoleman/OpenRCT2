/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3461: the starters' stalls are RCT2's own (D-3459). In an ordinary (RCT2-mode) zoo park one scripted guest buys
// food at the burger bar, a drink at the drinks stall, then uses the toilets, through the guests' own pathfinding and
// shop code, and is never absent or teleported on the way. No ambient spawns.

#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

#include <cstdlib>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kBurgerBar = "rct2.ride.burgb";
    constexpr std::string_view kDrinksStall = "rct2.ride.drnks";
    constexpr std::string_view kToilets = "rct2.ride.tlt1";
    constexpr uint8_t kLandHeight = 14;
    constexpr TileCoordsXY kPathFrom{ 2, 6 };
    constexpr TileCoordsXY kPathTo{ 12, 6 };
    constexpr TileCoordsXY kFoodTile{ 4, 7 };
    constexpr TileCoordsXY kDrinkTile{ 7, 7 };
    constexpr TileCoordsXY kToiletsTile{ 10, 7 };
    constexpr Direction kFacingPath = 3; // -y: the path runs along y = 6, so each stall's front faces it
    constexpr uint8_t kToiletNeed = 200; // over the guests' threshold for heading to the toilets
    constexpr int32_t kMaxStepPerTick = 4; // a guest walks at most a few units a tick; a teleport is a tile or more
    constexpr uint32_t kMaxTicks = 9000;

    uint32_t ItemsSold(const Ride& stall)
    {
        return stall.numPrimaryItemsSold + stall.numSecondaryItemsSold;
    }
} // namespace

class ZooRct2Stalls : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (std::getenv("ZOO_NO_RCT2") != nullptr)
            GTEST_SKIP() << "RCT2 mode only (D-3226)";
        if (context->GetObjectRepository().FindObject(kBurgerBar) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
        seed();
    }

    void headFor(EntityId id, const Ride& ride)
    {
        auto* guest = getGameState().entities.getEntity<Guest>(id);
        ASSERT_NE(guest, nullptr);
        guest->guestHeadingToRideId = ride.id;
        guest->resetPathfindGoal();
    }
};

TEST_F(ZooRct2Stalls, AGuestBuysFoodAndADrinkThenUsesTheToilets)
{
    auto base = ScriptedParkBuilder(gameState(), *context)
                    .map(16, 16)
                    .flatLand(kLandHeight)
                    .ownAll()
                    .loadObject(ScriptedParkBuilder::kDefaultSpecies)
                    .pathLine(kPathFrom, kPathTo)
                    .finish();
    ASSERT_TRUE(base.success) << base.error;
    auto attached = ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                        .shop(kBurgerBar, kFoodTile, kFacingPath)
                        .shop(kDrinksStall, kDrinkTile, kFacingPath)
                        .shop(kToilets, kToiletsTile, kFacingPath)
                        .boardRiders(kPathFrom, 1)
                        .finish();
    ASSERT_TRUE(attached.success) << attached.error;
    ASSERT_EQ(attached.rides.size(), 3u);
    ASSERT_EQ(attached.riders.size(), 1u);
    auto* food = GetRide(attached.rides[0]);
    auto* drink = GetRide(attached.rides[1]);
    auto* toilets = GetRide(attached.rides[2]);
    ASSERT_NE(food, nullptr);
    ASSERT_NE(drink, nullptr);
    ASSERT_NE(toilets, nullptr);
    const auto guestId = attached.riders.front();

    // boardRiders sends the guest to the last stall; go to the burger bar first, then each in turn once fed.
    headFor(guestId, *food);
    bool wentForDrink = false;
    bool wentForToilets = false;
    bool vanished = false;
    int32_t largestStep = 0;
    CoordsXY last{};
    uint32_t tick = 0;
    for (; tick < kMaxTicks; tick++)
    {
        auto* guest = getGameState().entities.getEntity<Guest>(guestId);
        if (guest == nullptr)
        {
            vanished = true;
            break;
        }
        const auto pos = guest->getLocation();
        if (tick != 0)
            largestStep = std::max(largestStep, std::max(std::abs(pos.x - last.x), std::abs(pos.y - last.y)));
        last = { pos.x, pos.y };
        if (!wentForDrink && ItemsSold(*food) > 0)
        {
            headFor(guestId, *drink);
            wentForDrink = true;
        }
        else if (wentForDrink && !wentForToilets && ItemsSold(*drink) > 0)
        {
            guest->toilet = kToiletNeed;
            headFor(guestId, *toilets);
            wentForToilets = true;
        }
        if (wentForToilets && toilets->totalCustomers > 0 && guest->state == PeepState::walking)
            break;
        this->tick(1);
    }

    EXPECT_FALSE(vanished) << "the guest vanished at tick " << tick;
    EXPECT_GT(ItemsSold(*food), 0u) << "the guest bought food at the burger bar";
    EXPECT_GT(ItemsSold(*drink), 0u) << "the guest bought a drink at the drinks stall";
    EXPECT_GT(toilets->totalCustomers, 0u) << "the guest used the toilets within " << tick << " ticks";
    EXPECT_LE(largestStep, kMaxStepPerTick) << "the guest jumped a tile in one tick";
}
