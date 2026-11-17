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
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/staff/ZookeeperBehaviour.h>
#include <openrct2/zoo/welfare/DungLevel.h>

#include <algorithm>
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
