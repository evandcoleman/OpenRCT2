/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M20 step 8 (spec §M20, D-3006): in an open-art-only zoo park a guest buys food at the zoo food stall and then uses
// the zoo toilets, through the guests' own pathfinding and shop code. One scripted guest; no ambient spawns.
//
// A per-tick trace of the guest (position, tile, state, sub-state) is checked against the presentation invariants:
//   - the guest exists every tick and never moves more than a walking step in one tick (no teleport);
//   - it is on the toilets' tile only while it uses them (entering, inside, leaving), and it crosses onto and off that
//     tile only over the door edge, from and to the path tile in front of it.
// The building's door overlay hides it on that tile (D-3009); nothing in the sim hides it. With ZOO_STALL_TRACE set the
// trace is written there as CSV for the native-pixel review.

#include "ScopedOpenMode.h"
#include "ZooTestFixture.h"

#include <cstdlib>
#include <fstream>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/RideCreateAction.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideEntry.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kFoodStall = "zoo.ride.food_stall";
    constexpr std::string_view kToilets = "zoo.ride.toilets";
    constexpr std::string_view kRct2Toilets = "rct2.ride.tlt1";
    constexpr uint8_t kLandHeight = 14;
    constexpr TileCoordsXY kPathFrom{ 2, 6 };
    constexpr TileCoordsXY kPathTo{ 10, 6 };
    constexpr TileCoordsXY kFoodTile{ 4, 7 };
    constexpr TileCoordsXY kToiletsTile{ 8, 7 };
    constexpr Direction kFacingPath = 3; // -y: the path runs along y = 6, so each stall's front faces it
    constexpr TileCoordsXY kToiletsDoorTile{ 8, 6 };
    constexpr uint8_t kToiletNeed = 200;   // over the guests' threshold for heading to the toilets
    constexpr int32_t kMaxStepPerTick = 4; // a guest walks at most a few units a tick; a teleport is a tile or more
    constexpr uint32_t kMaxTicks = 6000;

    struct TraceRow
    {
        uint32_t tick;
        bool exists;
        CoordsXYZ pos;
        TileCoordsXY tile;
        PeepState state;
        PeepRideSubState subState;
        uint8_t toilet;
    };

    // Burgers or chips: a guest tries the second item first (Guest::updateBuying), so count both.
    uint32_t FoodSold(const Ride& stall)
    {
        return stall.numPrimaryItemsSold + stall.numSecondaryItemsSold;
    }
} // namespace

class ZooStallOpenMode : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kFoodStall) == nullptr)
            GTEST_SKIP() << "the zoo objects are not installed (ninja -C build install)";
        seed();
    }

    // A zoo park whose scenario started without RCT2 art (D-2825): only open-art stalls may be built.
    void buildOpenArtZoo()
    {
        auto base = ScriptedParkBuilder(gameState(), *context)
                        .map(16, 16)
                        .flatLand(kLandHeight)
                        .ownAll()
                        .loadObject(ScriptedParkBuilder::kDefaultSpecies)
                        .ridesEnabled(false)
                        .pathLine(kPathFrom, kPathTo)
                        .finish();
        ASSERT_TRUE(base.success) << base.error;
        GetZooState(gameState()).features.openArtOnly = true;
    }

    TraceRow sample(uint32_t tick, EntityId id)
    {
        auto* guest = getGameState().entities.getEntity<Guest>(id);
        if (guest == nullptr)
            return { tick, false, {}, {}, PeepState::falling, PeepRideSubState::approachShop, 0 };
        const auto pos = guest->getLocation();
        return { tick, true, pos, TileCoordsXY(pos), guest->state, guest->rideSubState, guest->toilet };
    }

    static void writeTrace(const std::vector<TraceRow>& trace)
    {
        const char* path = std::getenv("ZOO_STALL_TRACE");
        if (path == nullptr)
            return;
        std::ofstream out(path);
        out << "tick,exists,x,y,z,tileX,tileY,state,subState,toilet\n";
        for (const auto& r : trace)
            out << r.tick << ',' << r.exists << ',' << r.pos.x << ',' << r.pos.y << ',' << r.pos.z << ',' << r.tile.x << ','
                << r.tile.y << ',' << static_cast<int>(r.state) << ',' << static_cast<int>(r.subState) << ','
                << static_cast<int>(r.toilet) << '\n';
    }
};

// The gate is real: the same open-art park refuses RCT2's toilets.
TEST_F(ZooStallOpenMode, TheRct2ToiletsAreRefused)
{
    ScopedOpenMode openMode;
    buildOpenArtZoo();
    auto attached = ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                        .shop(kRct2Toilets, kToiletsTile, kFacingPath)
                        .finish();
    EXPECT_FALSE(attached.success);
}

TEST_F(ZooStallOpenMode, AGuestBuysFoodThenUsesTheToilets)
{
    ScopedOpenMode openMode;
    buildOpenArtZoo();
    auto attached = ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                        .shop(kToilets, kToiletsTile, kFacingPath)
                        .shop(kFoodStall, kFoodTile, kFacingPath)
                        .boardRiders(kPathFrom, 1)
                        .finish();
    ASSERT_TRUE(attached.success) << attached.error;
    ASSERT_EQ(attached.rides.size(), 2u);
    ASSERT_EQ(attached.riders.size(), 1u);
    auto* toilets = GetRide(attached.rides[0]);
    auto* food = GetRide(attached.rides[1]);
    ASSERT_NE(toilets, nullptr);
    ASSERT_NE(food, nullptr);
    const auto guestId = attached.riders.front();

    std::vector<TraceRow> trace;
    bool sentToToilets = false;
    uint32_t tick = 0;
    for (; tick < kMaxTicks; tick++)
    {
        trace.push_back(sample(tick, guestId));
        if (!sentToToilets && FoodSold(*food) > 0)
        {
            // Fed: now it needs the toilets, and heads for them as boardRiders heads a rider for its ride.
            auto* guest = getGameState().entities.getEntity<Guest>(guestId);
            ASSERT_NE(guest, nullptr);
            guest->toilet = kToiletNeed;
            guest->guestHeadingToRideId = toilets->id;
            guest->resetPathfindGoal();
            sentToToilets = true;
        }
        if (sentToToilets && toilets->totalCustomers > 0 && trace.back().state == PeepState::walking)
            break;
        this->tick(1);
    }
    writeTrace(trace);

    EXPECT_GT(FoodSold(*food), 0u) << "the guest bought food";
    ASSERT_TRUE(sentToToilets);
    EXPECT_GT(toilets->totalCustomers, 0u) << "the guest used the toilets within " << tick << " ticks";
    EXPECT_LT(trace.back().toilet, kToiletNeed) << "using them relieved its need";

    // The trace invariants.
    bool everOnToilets = false;
    for (size_t i = 0; i < trace.size(); i++)
    {
        const auto& r = trace[i];
        SCOPED_TRACE("tick " + std::to_string(r.tick));
        ASSERT_TRUE(r.exists) << "the guest vanished";
        const bool onToilets = r.tile == kToiletsTile;
        everOnToilets |= onToilets;
        if (onToilets)
            EXPECT_TRUE(r.state == PeepState::enteringRide || r.state == PeepState::falling)
                << "on the toilets' tile in state " << static_cast<int>(r.state);
        if (i == 0)
            continue;
        const auto& p = trace[i - 1];
        const auto step = std::max(std::abs(r.pos.x - p.pos.x), std::abs(r.pos.y - p.pos.y));
        EXPECT_LE(step, kMaxStepPerTick) << "teleport from " << p.pos.x << "," << p.pos.y << " to " << r.pos.x << ","
                                         << r.pos.y;
        if ((p.tile == kToiletsTile) != onToilets)
        {
            const auto other = onToilets ? p.tile : r.tile;
            EXPECT_EQ(other, kToiletsDoorTile) << "crossed the toilets' edge from " << other.x << "," << other.y;
        }
    }
    EXPECT_TRUE(everOnToilets) << "the guest went inside";
}
