/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 (D-3409): a zookeeper with nothing more urgent services an aquarium's tanks. It walks to the path tile before the
// entrance, goes in (hidden, PeepState::servicingTanks), resets each tank in need in 160 ticks for its service cost,
// and comes out where it went in. Feeding and refilling come first; with no keeper the tanks are left alone.

#include "ZooAquariumFixture.h"

#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/peep/PeepPickupAction.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/management/Finance.h>
#include <openrct2/network/Network.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumCare.h>
#include <openrct2/zoo/aquarium/AquariumRules.h>
#include <openrct2/zoo/harness/AquariumTrace.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    constexpr std::string_view kMoonJelly = "zoo.animal.moon_jelly";
    // The path tile before the fixture's entrance (7, 11): the keeper goes in and comes out here.
    constexpr TileCoordsXY kServiceTile{ 7, 10 };
    constexpr uint32_t kServiceTicksPerTank = 160;
    constexpr uint32_t kMaxTicks = 6000;
} // namespace

class ZooAquariumKeeper : public ZooAquariumFixture
{
protected:
    // An aquarium with a reef and a jellyfish tank, both run down; no keeper yet.
    void buildDirtyAquarium()
    {
        build();
        if (HasFatalFailure())
            return;
        ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
        ASSERT_EQ(addTank(DisplayKind::jellyfish).error, GameActions::Status::ok);
        ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
        ASSERT_EQ(stock(1, kMoonJelly, 4).error, GameActions::Status::ok);
        auto& records = GetZooState(gameState()).aquariums.aquariums;
        for (auto& tank : records.front().tanks)
        {
            tank.water = 100;
            tank.food = 50;
        }
    }

    // A zookeeper standing on `tile` (a path tile), as the encounter fixture places one: the park has no guests and no
    // entrance for the hire action to put it by.
    Staff* hireKeeper(const TileCoordsXY& tile = kPathFrom)
    {
        GameActions::StaffHireNewAction action(false, StaffType::zookeeper, kObjectEntryIndexNull, 0);
        const auto result = run(action);
        EXPECT_EQ(result.error, GameActions::Status::ok);
        if (result.error != GameActions::Status::ok)
            return nullptr;
        auto* keeper = gameState().entities.tryGetEntity<Staff>(
            result.getData<GameActions::StaffHireNewActionResult>().StaffEntityId);
        if (keeper == nullptr)
            return nullptr;
        const auto location = TileCoordsXYZ(CoordsXYZ{ tile.toCoordsXY(), TileElementHeight(tile.toCoordsXY()) });
        EXPECT_EQ(keeper->place(location, true).error, GameActions::Status::ok);
        return keeper;
    }

    money64 feedSpend()
    {
        return gameState().park.expenditureTable[0][EnumValue(ExpenditureType::animalFeed)];
    }

    bool allClean()
    {
        const auto* found = record();
        return found != nullptr
            && std::ranges::all_of(found->tanks, [](const AquariumTank& t) { return t.water == kTankFull && t.food == kTankFull; });
    }

    // Ticks until `done` (or kMaxTicks), sampling the keeper each tick.
    PeepTrace traceKeeper(EntityId keeper, const std::function<bool()>& done)
    {
        PeepTrace trace;
        for (uint32_t i = 0; i < kMaxTicks && !done(); i++)
        {
            tick(1);
            const auto* staff = gameState().entities.getEntity<Staff>(keeper);
            if (staff == nullptr)
                break;
            trace.push_back(SamplePeep(gameState().currentTicks, *staff));
        }
        return trace;
    }
};

TEST(ZooAquariumTraceInvariants, CatchTeleportsFlickersAndForeignHiding)
{
    const CoordsXYZ door{ 7 * 32 + 16, 10 * 32 + 3, 112 };
    const CoordsXYZ hidden{ kLocationNull, 0, 0 };
    const auto mayHide = [](PeepState s) { return s == PeepState::servicingTanks; };

    const PeepTrace jump{ { 1, door, PeepState::walking }, { 2, { door.x + 64, door.y, door.z }, PeepState::walking } };
    EXPECT_EQ(TeleportsIn(jump).size(), 1u);

    const PeepTrace flicker{ { 1, door, PeepState::walking },
                             { 2, hidden, PeepState::servicingTanks },
                             { 3, door, PeepState::walking } };
    EXPECT_EQ(HiddenSpanFaults(flicker, { kServiceTile }, mayHide, kServiceTicksPerTank).size(), 1u);

    const PeepTrace foreign{ { 1, door, PeepState::walking },
                             { 2, hidden, PeepState::walking },
                             { 400, door, PeepState::walking } };
    EXPECT_FALSE(HiddenSpanFaults(foreign, { kServiceTile }, mayHide, kServiceTicksPerTank).empty());

    const PeepTrace elsewhere{ { 1, { 2 * 32 + 16, 10 * 32 + 16, 112 }, PeepState::walking },
                               { 2, hidden, PeepState::servicingTanks },
                               { 400, door, PeepState::walking } };
    EXPECT_FALSE(HiddenSpanFaults(elsewhere, { kServiceTile }, mayHide, kServiceTicksPerTank).empty());

    const PeepTrace good{ { 1, door, PeepState::walking },
                          { 2, hidden, PeepState::servicingTanks },
                          { 330, door, PeepState::walking } };
    EXPECT_TRUE(HiddenSpanFaults(good, { kServiceTile }, mayHide, kServiceTicksPerTank).empty());
}

TEST_F(ZooAquariumKeeper, AKeeperServicesADirtyAquariumHiddenOnlyAtItsEntrance)
{
    buildDirtyAquarium();
    auto* keeper = hireKeeper();
    ASSERT_NE(keeper, nullptr);
    const auto keeperId = keeper->id;
    const auto spendBefore = feedSpend();

    // Until the keeper has been in and come out again.
    bool wentIn = false;
    const auto trace = traceKeeper(keeperId, [this, keeperId, &wentIn] {
        const auto* staff = gameState().entities.getEntity<Staff>(keeperId);
        if (staff == nullptr)
            return true;
        wentIn = wentIn || staff->x == kLocationNull;
        return wentIn && staff->x != kLocationNull;
    });

    ASSERT_TRUE(wentIn) << "the keeper never went in within " << kMaxTicks << " ticks";
    ASSERT_FALSE(trace.empty());
    EXPECT_TRUE(trace.back().visible()) << "the keeper never came out";
    // Both tanks were in need; each is serviced once and needs nothing now (a day start may have nibbled one since).
    const auto expectedCost = GetTankSpec(DisplayKind::reef).serviceCost + GetTankSpec(DisplayKind::jellyfish).serviceCost;
    EXPECT_EQ(feedSpend(), spendBefore - expectedCost);
    for (const auto& tank : record()->tanks)
        EXPECT_FALSE(NeedsService(tank)) << "water " << int(tank.water) << " food " << int(tank.food);
    EXPECT_TRUE(record()->serviceKeeper.IsNull()) << "the claim outlived the service";

    const auto hiddenTicks = std::ranges::count_if(trace, [](const PeepSample& s) { return !s.visible(); });
    EXPECT_GE(hiddenTicks, static_cast<std::ptrdiff_t>(2 * kServiceTicksPerTank)) << "two tanks take 160 ticks each";
    const auto jumps = TeleportsIn(trace);
    EXPECT_TRUE(jumps.empty()) << jumps.front();
    const auto faults = HiddenSpanFaults(
        trace, { kServiceTile }, [](PeepState s) { return s == PeepState::servicingTanks; }, kServiceTicksPerTank);
    EXPECT_TRUE(faults.empty()) << faults.front();
}

TEST_F(ZooAquariumKeeper, WithNoKeeperTheTanksAreLeftAlone)
{
    buildDirtyAquarium();
    tick(2000);
    ASSERT_NE(record(), nullptr);
    for (const auto& tank : record()->tanks)
        EXPECT_LT(tank.water, 128);
}

TEST_F(ZooAquariumKeeper, CleanTanksDrawNoKeeper)
{
    build();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    auto* keeper = hireKeeper();
    ASSERT_NE(keeper, nullptr);
    const auto trace = traceKeeper(keeper->id, [] { return false; });
    EXPECT_TRUE(std::ranges::none_of(trace, [](const PeepSample& s) { return s.state == PeepState::servicingTanks; }));
}

TEST_F(ZooAquariumKeeper, AKeeperLeftInsideWithNoRecordComesOutWhereItWentIn)
{
    buildDirtyAquarium();
    auto* keeper = hireKeeper();
    ASSERT_NE(keeper, nullptr);
    const auto keeperId = keeper->id;
    // Into the building by hand, as a load whose record was dropped would leave it.
    tick(4);
    keeper = gameState().entities.getEntity<Staff>(keeperId);
    keeper->nextLoc = { kServiceTile.toCoordsXY(), kGroundZ };
    keeper->var37 = 1; // the entrance is south of the path tile
    keeper->setState(PeepState::servicingTanks);
    keeper->subState = 1;
    keeper->moveTo({ kLocationNull, 0, 0 });

    const auto trace = traceKeeper(keeperId, [this, keeperId] {
        const auto* staff = gameState().entities.getEntity<Staff>(keeperId);
        return staff != nullptr && staff->x != kLocationNull;
    });

    const auto* out = gameState().entities.getEntity<Staff>(keeperId);
    ASSERT_NE(out, nullptr);
    EXPECT_NE(out->x, kLocationNull) << "the keeper stayed hidden";
    EXPECT_NE(out->state, PeepState::servicingTanks);
    EXPECT_EQ(TileCoordsXY(out->getLocation()), kServiceTile);
}

TEST_F(ZooAquariumKeeper, FeedingAPenComesBeforeTheTanks)
{
    buildDirtyAquarium();
    // A pen north of the path, its south fence on the path: a feed point the keeper can reach.
    ScriptedParkBuilder pen(gameState(), *context, ScriptedParkBuilder::Mode::attach);
    const auto built = pen.fenceRect({ 10, 7 }, { 12, 9 }).animal({ 11, 8 }).finish();
    ASSERT_TRUE(built.success) << built.error;
    // Nearer the aquarium than the pen, so only the priority sends it to the pen first.
    auto* hired = hireKeeper(kPathFrom);
    ASSERT_NE(hired, nullptr);
    const auto keeper = hired->id;

    const auto trace = traceKeeper(keeper, [this, keeper] {
        const auto* staff = gameState().entities.getEntity<Staff>(keeper);
        return staff != nullptr && (staff->state == PeepState::feedingAnimals || staff->state == PeepState::servicingTanks);
    });

    ASSERT_FALSE(trace.empty());
    EXPECT_EQ(trace.back().state, PeepState::feedingAnimals) << "the keeper went to the tanks before the hungry pen";
}

// D-3438: a keeper comes out where walking, 2 units a step, can still land exactly on a tile centre, as stepping through
// a pen gate needs (PenVisit::Start, no tolerance). Out on an odd spot, Fernley's four keepers once stood at a gate
// for good and the pens starved.
TEST_F(ZooAquariumKeeper, AKeeperComesOutWhereItCanStillWalkOntoATileCentre)
{
    buildDirtyAquarium();
    auto* hired = hireKeeper();
    ASSERT_NE(hired, nullptr);
    const auto keeperId = hired->id;
    bool wentIn = false;
    traceKeeper(keeperId, [this, keeperId, &wentIn] {
        const auto* staff = gameState().entities.getEntity<Staff>(keeperId);
        if (staff == nullptr)
            return true;
        wentIn = wentIn || staff->x == kLocationNull;
        return wentIn && staff->x != kLocationNull;
    });
    auto* keeper = gameState().entities.getEntity<Staff>(keeperId);
    ASSERT_TRUE(wentIn);
    ASSERT_NE(keeper, nullptr);
    ASSERT_NE(keeper->x, kLocationNull) << "the keeper never came out";

    const CoordsXY from{ keeper->x, keeper->y };
    const auto centre = from.toTileCentre();
    keeper->setDestination(centre, 0);
    // A tile is 32 units across: 16 steps reach its centre from anywhere on it.
    constexpr int kMaxSteps = 32;
    bool arrived = false;
    for (int step = 0; step < kMaxSteps && !arrived; step++)
    {
        const auto next = keeper->updateAction();
        arrived = !next.has_value();
        if (next.has_value())
            keeper->moveTo({ *next, keeper->z });
    }
    EXPECT_TRUE(arrived) << "out at (" << from.x << ", " << from.y << "), the keeper never lands on (" << centre.x << ", "
                         << centre.y << ")";
}

// D-3440: a keeper inside an aquarium is hidden (x is kLocationNull) and cannot be picked up, like a guest on a ride. A
// pickup cancelled with Esc puts the peep back at the x it was lifted from, so a keeper lifted from inside stayed
// lifted: invisible, out of work and still paid.
TEST_F(ZooAquariumKeeper, AKeeperInsideCannotBeLiftedOutAndStranded)
{
    buildDirtyAquarium();
    auto* hired = hireKeeper();
    ASSERT_NE(hired, nullptr);
    const auto keeperId = hired->id;
    traceKeeper(keeperId, [this, keeperId] {
        const auto* staff = gameState().entities.getEntity<Staff>(keeperId);
        return staff == nullptr || staff->x == kLocationNull;
    });
    const auto* inside = gameState().entities.getEntity<Staff>(keeperId);
    ASSERT_NE(inside, nullptr);
    ASSERT_EQ(inside->x, kLocationNull) << "the keeper never went in";
    ASSERT_EQ(inside->state, PeepState::servicingTanks);

    // The player lifts it, then cancels: the cancel carries the x the pickup recorded.
    const auto owner = Network::GetCurrentPlayerId();
    run(GameActions::PeepPickupAction(GameActions::PeepPickupType::pickup, keeperId, inside->getLocation(), owner));
    run(GameActions::PeepPickupAction(
        GameActions::PeepPickupType::cancel, keeperId, { Network::GetPickupPeepOldX(owner), 0, 0 }, owner));

    traceKeeper(keeperId, [this, keeperId] {
        const auto* staff = gameState().entities.getEntity<Staff>(keeperId);
        return staff == nullptr || staff->x != kLocationNull;
    });
    const auto* after = gameState().entities.getEntity<Staff>(keeperId);
    ASSERT_NE(after, nullptr);
    EXPECT_NE(after->state, PeepState::picked) << "the keeper is still held";
    EXPECT_NE(after->x, kLocationNull) << "the keeper never came back into view";
}

// Two keepers starting together do not both walk to the same aquarium (D-3525): the second leaves it to the first.
TEST_F(ZooAquariumKeeper, TwoKeepersDoNotBothHeadForTheSameAquarium)
{
    buildDirtyAquarium();
    auto* first = hireKeeper();
    auto* second = hireKeeper();
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    const auto ids = std::array{ first->id, second->id };

    size_t mostAtOnce = 0;
    bool serviced = false;
    for (uint32_t t = 0; t < kMaxTicks && !serviced; t++)
    {
        tick(1);
        size_t at = 0;
        for (const auto id : ids)
        {
            const auto* keeper = gameState().entities.getEntity<Staff>(id);
            const bool walking = keeper->state == PeepState::patrolling && !keeper->pathfindGoal.isNull()
                && keeper->pathfindGoal.x == kServiceTile.x && keeper->pathfindGoal.y == kServiceTile.y;
            at += (walking || keeper->state == PeepState::servicingTanks) ? 1 : 0;
        }
        mostAtOnce = std::max(mostAtOnce, at);
        serviced = record() != nullptr && !AnyTankNeedsService(*record());
    }
    EXPECT_TRUE(serviced) << "the tanks were never serviced";
    EXPECT_EQ(mostAtOnce, 1u) << "both keepers headed for the same aquarium";
}
