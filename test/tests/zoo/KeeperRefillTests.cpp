/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FakeEnclosureMapView.h"
#include "StaffMotionTrace.h"
#include "ZooTestFixture.h"

#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/care/WaterSupply.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <openrct2/zoo/staff/ZookeeperBehaviour.h>

#include <algorithm>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// M11 keepers refill troughs below half through a pen's gate (D-2102, D-2106).
namespace
{
    const auto kAnywhere = [](const TileCoordsXY&) { return true; };

    struct TwoPens
    {
        FakeEnclosureMapView map{ 24, 12 };
        EnclosureRegistry registry;
        EnclosureId west;
        EnclosureId east;

        explicit TwoPens(bool westGate = true)
        {
            map.fenceRect({ 2, 2 }, { 4, 4 }).path({ 5, 3 });
            if (westGate)
                map.gate({ 4, 3 }, kEast);
            map.fenceRect({ 14, 2 }, { 16, 4 }).gate({ 14, 3 }, kWest).path({ 13, 3 });
            west = *registry.createForRegion(map, { 3, 3 });
            east = *registry.createForRegion(map, { 15, 3 });
        }
    };
} // namespace

TEST(ZooKeeperRefillChoice, PicksTheGateOfAPenWithATroughBelowHalf)
{
    TwoPens pens;
    // The east pen is nearer, but its trough is at half: only the west one is low.
    const std::vector<TroughLevel> westLow{ { { 3, 3 }, 112, 1 }, { { 15, 3 }, 112, kTroughCapacityDrinks / 2 } };
    const auto gate = FindGateToRefill(pens.registry, westLow, pens.map, { 12, 3 }, kAnywhere);
    ASSERT_TRUE(gate.has_value());
    EXPECT_EQ(gate->pathTile.x, 5);

    const std::vector<TroughLevel> bothLow{ { { 3, 3 }, 112, 0 }, { { 15, 3 }, 112, 1 } };
    const auto nearest = FindGateToRefill(pens.registry, bothLow, pens.map, { 12, 3 }, kAnywhere);
    ASSERT_TRUE(nearest.has_value());
    EXPECT_EQ(nearest->pathTile.x, 13);

    const std::vector<TroughLevel> full{ { { 3, 3 }, 112, kTroughCapacityDrinks } };
    EXPECT_FALSE(FindGateToRefill(pens.registry, full, pens.map, { 12, 3 }, kAnywhere).has_value());
    EXPECT_FALSE(
        FindGateToRefill(pens.registry, westLow, pens.map, { 12, 3 }, [](const TileCoordsXY& tile) { return tile.x > 10; })
            .has_value());
}

TEST(ZooKeeperRefillChoice, GatelessPenHasNoWayIn)
{
    TwoPens pens(false);
    const std::vector<TroughLevel> westLow{ { { 3, 3 }, 112, 0 } };
    EXPECT_FALSE(FindGateToRefill(pens.registry, westLow, pens.map, { 6, 3 }, kAnywhere).has_value());
}

// The m1 pen (11-15 x 14-18), its trough and its keeper, with the gate onto the path loop at (16, 16).
class ZooKeeperRefill : public ZooTestFixture
{
protected:
    static constexpr uint32_t kVisitTicks = 6000;
    static constexpr TileCoordsXY kGateInside{ 15, 16 };
    static constexpr TileCoordsXY kGatePath{ 16, 16 };
    static constexpr uint16_t kLow = 1;

    void build(bool gate = true)
    {
        const auto* scenario = FindScriptedScenario("m1-capybara");
        ASSERT_NE(scenario, nullptr);
        auto options = scenario->defaults;
        options.gate = gate;
        seed();
        const auto built = scenario->build(gameState(), *context, options);
        ASSERT_TRUE(built.success) << built.error;
        tick(1);
        ASSERT_EQ(zoo().troughLevels.size(), 1u);
    }

    ZooState& zoo()
    {
        return GetZooState(gameState());
    }

    uint16_t troughLevel()
    {
        return zoo().troughLevels.empty() ? 0 : zoo().troughLevels.front().level;
    }

    void setTroughLevel(uint16_t level)
    {
        zoo().troughLevels.front().level = level;
        zoo().habitatsDirty = true;
    }

    void stockFood()
    {
        for (const auto& pen : zoo().enclosures.all())
            zoo().enclosures.addFood(pen.id, 1000);
    }

    void dropDung(const TileCoordsXY& tile)
    {
        const auto centre = tile.toCoordsXY().toTileCentre();
        ASSERT_NE(Dung::create(gameState(), { centre, TileElementHeight(centre) }, 0, 0), nullptr);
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

TEST_F(ZooKeeperRefill, RefillsLowTroughThroughGate)
{
    ASSERT_NO_FATAL_FAILURE(build());
    stockFood();
    clearDung();
    setTroughLevel(kLow);
    auto* keeper = Keeper();
    ASSERT_NE(keeper, nullptr);

    StaffMotionTrace trace(*keeper, InPen, kGateInside, kGatePath);
    bool refillVisit = false;
    bool refilled = false;
    bool cameOut = false;
    for (uint32_t t = 0; t < kVisitTicks && !cameOut; t++)
    {
        tickWithoutDung(1);
        trace.observe(t);
        const bool tending = keeper->state == PeepState::tendingEnclosure;
        refillVisit = refillVisit || (tending && PenVisit::KindOf(*keeper) == PenVisit::TaskKind::refill);
        refilled = refilled || (trace.wentIn() && troughLevel() == kTroughCapacityDrinks);
        cameOut = trace.wentIn() && !trace.inPen() && !tending;
    }

    EXPECT_TRUE(trace.violations().empty()) << trace.firstViolation();
    EXPECT_TRUE(refillVisit);
    EXPECT_TRUE(trace.wentIn());
    EXPECT_TRUE(refilled);
    EXPECT_TRUE(cameOut);
}

TEST_F(ZooKeeperRefill, FeedBeatsRefillBeatsClean)
{
    // The pen starts with no food, a low trough and a pile: the keeper feeds, then refills, then cleans.
    ASSERT_NO_FATAL_FAILURE(build());
    clearDung();
    setTroughLevel(kLow);
    ASSERT_NO_FATAL_FAILURE(dropDung({ 12, 15 }));
    auto* keeper = Keeper();
    ASSERT_NE(keeper, nullptr);

    std::vector<std::string> jobs;
    std::string current;
    for (uint32_t t = 0; t < 3 * kVisitTicks && jobs.size() < 3; t++)
    {
        tick(1);
        std::string job;
        if (keeper->state == PeepState::feedingAnimals)
            job = "feed";
        else if (keeper->state == PeepState::tendingEnclosure)
            job = PenVisit::KindOf(*keeper) == PenVisit::TaskKind::refill ? "refill" : "clean";
        if (!job.empty() && job != current)
            jobs.push_back(job);
        current = job;
    }

    EXPECT_EQ(jobs, (std::vector<std::string>{ "feed", "refill", "clean" }));
}

TEST_F(ZooKeeperRefill, GatelessPenNeverRefilled)
{
    ASSERT_NO_FATAL_FAILURE(build(false));
    stockFood();
    setTroughLevel(kLow);
    auto* keeper = Keeper();
    ASSERT_NE(keeper, nullptr);

    bool entered = false;
    uint16_t highest = 0;
    for (uint32_t t = 0; t < kVisitTicks; t++)
    {
        tickWithoutDung(1);
        entered = entered || keeper->state == PeepState::tendingEnclosure;
        highest = std::max(highest, troughLevel());
    }

    EXPECT_FALSE(entered);
    EXPECT_LE(highest, kLow);
}
