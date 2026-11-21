/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FakeEnclosureMapView.h"
#include "ZooTestFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalRemoveAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <openrct2/zoo/staff/ZookeeperBehaviour.h>
#include <openrct2/zoo/welfare/DungLevel.h>

#include <algorithm>
#include <limits>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// M5 keepers go into pens through a gate and clean up dung (D-1409).
namespace
{
    const auto kAnywhere = [](const TileCoordsXY&) { return true; };

    struct TwoPens
    {
        FakeEnclosureMapView map{ 24, 12 };
        EnclosureRegistry registry;
        EnclosureId west;
        EnclosureId east;

        TwoPens()
        {
            map.fenceRect({ 2, 2 }, { 4, 4 }).gate({ 4, 3 }, kEast).path({ 5, 3 });
            map.fenceRect({ 14, 2 }, { 16, 4 }).gate({ 14, 3 }, kWest).path({ 13, 3 });
            west = *registry.createForRegion(map, { 3, 3 });
            east = *registry.createForRegion(map, { 15, 3 });
        }
    };
} // namespace

TEST(ZooKeeperTending, PicksTheNearestGateOfAPenWithDung)
{
    TwoPens pens;
    const std::vector<EnclosureDung> both{ { pens.west, 2 }, { pens.east, 1 } };
    const auto nearEast = FindGateToClean(pens.registry, both, { 12, 3 }, kAnywhere);
    ASSERT_TRUE(nearEast.has_value());
    EXPECT_EQ(nearEast->pathTile.x, 13);
    const auto nearWest = FindGateToClean(pens.registry, both, { 6, 3 }, kAnywhere);
    ASSERT_TRUE(nearWest.has_value());
    EXPECT_EQ(nearWest->pathTile.x, 5);
}

TEST(ZooKeeperTending, IgnoresCleanPensAndGatesOutsideThePatrol)
{
    TwoPens pens;
    const std::vector<EnclosureDung> eastOnly{ { pens.east, 1 } };
    const auto gate = FindGateToClean(pens.registry, eastOnly, { 6, 3 }, kAnywhere);
    ASSERT_TRUE(gate.has_value());
    EXPECT_EQ(gate->pathTile.x, 13);
    EXPECT_FALSE(FindGateToClean(pens.registry, {}, { 6, 3 }, kAnywhere).has_value());
    EXPECT_FALSE(FindGateToClean(
                     pens.registry, eastOnly, { 6, 3 }, [](const TileCoordsXY& tile) { return tile.x < 10; })
                     .has_value());
}

// Per-tick trace of the keeper through a whole cleaning visit (game-presentation rules: no
// teleports, continuous visibility, the fence crossed only at the gate).
class ZooKeeperVisit : public ZooTestFixture
{
protected:
    static constexpr int32_t kMaxStepPerTick = 4; // world units; keepers walk 1-2
    static constexpr int32_t kMaxRisePerTick = 2;
    static constexpr uint32_t kVisitTicks = 6000;
    static constexpr TileCoordsXY kGateInside{ 15, 16 };
    static constexpr TileCoordsXY kGatePath{ 16, 16 };

    void SetUp() override
    {
        ZooTestFixture::SetUp();
        const auto* scenario = FindScriptedScenario("m5-capybara");
        ASSERT_NE(scenario, nullptr);
        seed();
        const auto built = scenario->build(gameState(), *context, scenario->defaults);
        ASSERT_TRUE(built.success) << built.error;
        tick(1);
    }

    static Staff* Keeper()
    {
        for (auto* staff : EntityList<Staff>())
            if (staff->assignedStaffType == StaffType::zookeeper)
                return staff;
        return nullptr;
    }

    static bool InPen(const TileCoordsXY& tile)
    {
        return tile.x >= 11 && tile.x <= 15 && tile.y >= 14 && tile.y <= 18;
    }
};

TEST_F(ZooKeeperVisit, KeeperWalksInThroughTheGateCleansAndWalksOut)
{
    std::vector<EntityId> piles;
    for (const TileCoordsXY tile : { TileCoordsXY{ 12, 15 }, TileCoordsXY{ 13, 17 }, TileCoordsXY{ 14, 14 } })
    {
        const auto centre = tile.toCoordsXY().toTileCentre();
        auto* dung = Dung::create(gameState(), { centre, TileElementHeight(centre) }, 0, 0);
        ASSERT_NE(dung, nullptr);
        piles.push_back(dung->id);
    }
    auto* keeper = Keeper();
    ASSERT_NE(keeper, nullptr);

    std::vector<std::string> violations;
    const auto note = [&](const std::string& what) {
        if (violations.size() < 10)
            violations.push_back(what);
    };
    auto previous = keeper->getLocation();
    bool wentIn = false;
    bool cameOut = false;
    for (uint32_t t = 0; t < kVisitTicks && !cameOut; t++)
    {
        tick(1);
        const auto now = keeper->getLocation();
        if (now.x == kLocationNull)
        {
            note("hidden at tick " + std::to_string(t));
            continue;
        }
        const auto step = std::abs(now.x - previous.x) + std::abs(now.y - previous.y);
        if (step > kMaxStepPerTick)
            note("moved " + std::to_string(step) + " at tick " + std::to_string(t));
        if (std::abs(now.z - previous.z) > kMaxRisePerTick)
            note("rose " + std::to_string(now.z - previous.z) + " at tick " + std::to_string(t));
        const TileCoordsXY from{ CoordsXY{ previous } };
        const TileCoordsXY to{ CoordsXY{ now } };
        if (InPen(from) != InPen(to) && !((from == kGateInside && to == kGatePath) || (from == kGatePath && to == kGateInside)))
            note("crossed the fence away from the gate at tick " + std::to_string(t));
        wentIn = wentIn || InPen(to);
        cameOut = wentIn && !InPen(to) && keeper->state != PeepState::tendingEnclosure;
        previous = now;
    }

    EXPECT_TRUE(violations.empty()) << violations.front();
    EXPECT_TRUE(wentIn);
    EXPECT_TRUE(cameOut);
    for (const auto id : piles)
        EXPECT_EQ(gameState().entities.getEntity<Dung>(id), nullptr) << "pile " << id.ToUnderlying() << " left behind";
}

// The keeper Evan saw stuck in the pen corner (D-3523): it reaches a path tile within a couple of units of the
// centre (feeding leaves it on an odd fence spot), and the visit's own legs asked for an exact arrival while a
// walking step is two units, so one unit off the centre line the keeper stepped back and forth for good. A keeper
// that starts a visit a unit off the centre line still goes in, cleans and comes out, even when its destination was
// saved with the exact arrival.
TEST_F(ZooKeeperVisit, KeeperAUnitOffTheCentreLineStillGoesInAndCleans)
{
    const auto centre = TileCoordsXY{ 12, 15 }.toCoordsXY().toTileCentre();
    auto* dung = Dung::create(gameState(), { centre, TileElementHeight(centre) }, 0, 0);
    ASSERT_NE(dung, nullptr);
    const auto pile = dung->id;
    auto* keeper = Keeper();
    ASSERT_NE(keeper, nullptr);

    bool nudged = false;
    bool cameOut = false;
    bool wentIn = false;
    for (uint32_t t = 0; t < kVisitTicks && !cameOut; t++)
    {
        tick(1);
        if (!nudged && keeper->state == PeepState::tendingEnclosure && PenVisit::StepOf(*keeper) == PenVisit::Step::entering)
        {
            keeper->moveTo({ keeper->x, keeper->y + 1, keeper->z });
            // And a destination saved with the old exact arrival: a save made while stuck must free the keeper too.
            keeper->destinationTolerance = 0;
            nudged = true;
        }
        wentIn = wentIn || InPen(TileCoordsXY{ CoordsXY{ keeper->x, keeper->y } });
        cameOut = wentIn && !InPen(TileCoordsXY{ CoordsXY{ keeper->x, keeper->y } })
            && keeper->state != PeepState::tendingEnclosure;
    }
    ASSERT_TRUE(nudged) << "the keeper never started a visit";
    EXPECT_TRUE(wentIn);
    EXPECT_TRUE(cameOut) << "still in the visit after " << kVisitTicks << " ticks";
    EXPECT_EQ(gameState().entities.getEntity<Dung>(pile), nullptr) << "the pile was left behind";
}

// Review P1: a pen that dissolves or loses its gate mid-visit must not trap the keeper inside the
// fence ring (core off-path wandering never crosses a wall, doors included).
class ZooKeeperStranded : public ZooKeeperVisit
{
protected:
    static constexpr uint32_t kMaxTicksToGetOut = 1500;

    // Drops piles and ticks until the keeper is walking inside the pen.
    Staff* keeperInside()
    {
        for (const TileCoordsXY tile : { TileCoordsXY{ 11, 18 }, TileCoordsXY{ 12, 17 }, TileCoordsXY{ 11, 14 } })
        {
            const auto centre = tile.toCoordsXY().toTileCentre();
            if (Dung::create(gameState(), { centre, TileElementHeight(centre) }, 0, 0) == nullptr)
                return nullptr;
        }
        auto* keeper = Keeper();
        for (uint32_t t = 0; t < kVisitTicks && keeper != nullptr; t++)
        {
            tick(1);
            const TileCoordsXY here{ CoordsXY{ keeper->x, keeper->y } };
            if (keeper->state == PeepState::tendingEnclosure && InPen(here) && here != kGateInside)
                return keeper;
        }
        return nullptr;
    }

    void removeAllAnimals()
    {
        std::vector<EntityId> ids;
        for (const auto* animal : EntityList<Animal>())
            ids.push_back(animal->id);
        gInUpdateCode = true;
        for (const auto id : ids)
        {
            const AnimalRemoveAction remove(id);
            EXPECT_EQ(GameActions::Execute(&remove, gameState()).error, GameActions::Status::ok);
        }
        gInUpdateCode = false;
    }

    // Ticks until the keeper stands on a footpath outside the pen, out of the tending state.
    // Returns violations of the motion rules; `maxStep` is the largest per-tick move allowed.
    std::vector<std::string> tickUntilOut(
        Staff& keeper, int32_t maxStep, bool& gotOut, TileCoordsXY gateInside = kGateInside, TileCoordsXY gatePath = kGatePath)
    {
        std::vector<std::string> violations;
        auto previous = keeper.getLocation();
        gotOut = false;
        for (uint32_t t = 0; t < kMaxTicksToGetOut && !gotOut; t++)
        {
            tick(1);
            const auto now = keeper.getLocation();
            const auto step = std::abs(now.x - previous.x) + std::abs(now.y - previous.y);
            if ((step > maxStep || std::abs(now.z - previous.z) > kMaxRisePerTick) && violations.size() < 5)
                violations.push_back("moved " + std::to_string(step) + " at tick " + std::to_string(t));
            const TileCoordsXY here{ CoordsXY{ now } };
            const TileCoordsXY before{ CoordsXY{ previous } };
            const bool atGate = (before == gateInside && here == gatePath) || (before == gatePath && here == gateInside);
            if (InPen(before) != InPen(here) && step <= kMaxStepPerTick && !atGate && violations.size() < 5)
                violations.push_back("walked through the fence at tick " + std::to_string(t));
            gotOut = !InPen(here) && keeper.state != PeepState::tendingEnclosure && !keeper.getNextIsSurface()
                && MapGetPathElementAt(TileCoordsXYZ{ keeper.nextLoc }) != nullptr;
            previous = now;
        }
        return violations;
    }
};

TEST_F(ZooKeeperStranded, WalksBackOutThroughTheGateWhenThePenDissolves)
{
    auto* keeper = keeperInside();
    ASSERT_NE(keeper, nullptr) << "the keeper never went in";
    removeAllAnimals(); // the fence ring stays; the pen and its dung go on the next tick

    bool gotOut = false;
    const auto violations = tickUntilOut(*keeper, kMaxStepPerTick, gotOut);
    EXPECT_TRUE(gotOut) << "still inside the fence after " << kMaxTicksToGetOut << " ticks";
    EXPECT_TRUE(violations.empty()) << violations.front();
    EXPECT_EQ(TileCoordsXY(CoordsXY{ keeper->x, keeper->y }), kGatePath) << "left by the gate it came in through";
}

// Evan's "this zookeeper is stuck here" (D-3520): a keeper the player drops inside a pen is off the path, so the
// keeper never picks a task and wanders against the fence for good. It has to walk out by the gate like any
// stranded keeper, without crossing the fence anywhere else.
TEST_F(ZooKeeperStranded, WalksOutThroughTheGateWhenDroppedInsideAPen)
{
    for (const TileCoordsXY drop : { TileCoordsXY{ 11, 14 }, TileCoordsXY{ 15, 14 }, TileCoordsXY{ 15, 18 } })
    {
        SCOPED_TRACE("dropped at " + std::to_string(drop.x) + "," + std::to_string(drop.y));
        auto* keeper = Keeper();
        ASSERT_NE(keeper, nullptr);
        keeper->pickup();
        const auto at = TileCoordsXYZ{ CoordsXYZ{ drop.toCoordsXY(), TileElementHeight(drop.toCoordsXY()) } };
        ASSERT_EQ(keeper->place(at, true).error, GameActions::Status::ok);

        bool gotOut = false;
        const auto violations = tickUntilOut(*keeper, kMaxStepPerTick, gotOut);
        EXPECT_TRUE(gotOut) << "still inside the fence after " << kMaxTicksToGetOut << " ticks";
        EXPECT_TRUE(violations.empty()) << violations.front();
    }
}

TEST_F(ZooKeeperStranded, IsPutOnTheNearestPathWhenTheGateIsGone)
{
    auto* keeper = keeperInside();
    ASSERT_NE(keeper, nullptr) << "the keeper never went in";
    // The gate becomes a plain fence panel: the ring stays closed with no way through.
    auto swapped = ScriptedParkBuilder(gameState(), *context)
                       .removeFence(kGateInside, kEast)
                       .fence(kGateInside, kEast, kSteelFenceObject)
                       .finish();
    ASSERT_TRUE(swapped.success) << swapped.error;
    removeAllAnimals();

    bool gotOut = false;
    // One jump onto the path is allowed here: no path can be walked to. Walking through a fence is not.
    const auto violations = tickUntilOut(*keeper, std::numeric_limits<int32_t>::max(), gotOut);
    EXPECT_TRUE(gotOut) << "still inside the fence after " << kMaxTicksToGetOut << " ticks";
    EXPECT_TRUE(violations.empty()) << violations.front();
}

TEST_F(ZooKeeperStranded, WalksOutThroughAnotherGateWhenItsGateIsGone)
{
    auto* keeper = keeperInside();
    ASSERT_NE(keeper, nullptr) << "the keeper never went in";
    // The entry gate becomes a plain panel and a new gate opens on the far (west) side.
    constexpr TileCoordsXY kWestInside{ 11, 16 };
    constexpr TileCoordsXY kWestPath{ 10, 16 };
    auto rebuilt = ScriptedParkBuilder(gameState(), *context)
                       .removeFence(kGateInside, kEast)
                       .fence(kGateInside, kEast, kSteelFenceObject)
                       .removeFence(kWestInside, kWest)
                       .fence(kWestInside, kWest, kGateObject)
                       .pathLine(kWestPath, kWestPath)
                       .finish();
    ASSERT_TRUE(rebuilt.success) << rebuilt.error;
    removeAllAnimals();

    bool gotOut = false;
    const auto violations = tickUntilOut(*keeper, kMaxStepPerTick, gotOut, kWestInside, kWestPath);
    EXPECT_TRUE(gotOut) << "still inside the fence after " << kMaxTicksToGetOut << " ticks";
    EXPECT_TRUE(violations.empty()) << violations.front();
    EXPECT_EQ(TileCoordsXY(CoordsXY{ keeper->x, keeper->y }), kWestPath) << "walked out by the new gate";
}

// A footpath built inside the pen dissolves it (pathInside) while the fence ring stays closed:
// the keeper still has to walk out by the gate, not be left to wander inside the walls.
TEST_F(ZooKeeperStranded, WalksOutThroughTheGateWhenAPathIsBuiltInside)
{
    auto* keeper = keeperInside();
    ASSERT_NE(keeper, nullptr) << "the keeper never went in";
    constexpr TileCoordsXY kPathInside{ 13, 18 };
    auto built = ScriptedParkBuilder(gameState(), *context).pathLine(kPathInside, kPathInside).finish();
    ASSERT_TRUE(built.success) << built.error;

    bool gotOut = false;
    const auto violations = tickUntilOut(*keeper, kMaxStepPerTick, gotOut);
    EXPECT_TRUE(gotOut) << "still inside the fence after " << kMaxTicksToGetOut << " ticks";
    EXPECT_TRUE(violations.empty()) << violations.front();
    EXPECT_EQ(TileCoordsXY(CoordsXY{ keeper->x, keeper->y }), kGatePath) << "left by the gate it came in through";
}
