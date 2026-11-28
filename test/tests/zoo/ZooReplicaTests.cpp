/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Replica v0 (test/tests/testdata/zoo/layouts/bronx-v0.json, frozen pre-M29 fixture written by tools/zoo-layout/make_replica.py): the Bronx Zoo layout parses,
// builds and validates. Every pen is one enclosure of exactly its own tiles, and every gate has a path across it that joins
// the entrance by the engine's own path connections. Fast: the build is a fraction of a second.

#include "LayoutSlopeChecks.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <set>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    using Clock = std::chrono::steady_clock;

    // Fewer pens than this means the generator lost zones; the replica has about forty.
    constexpr size_t kMinPens = 30;
    // Pens with a fence on a slope: 29 of the 31 at M25b, so a floor of 20 says "most", not "all"; flat terracing again
    // would take it to 0.
    constexpr size_t kMinHillsidePens = 20;

    std::string ReplicaPath()
    {
        return std::string(ZOO_TEST_DATA_DIR) + "/layouts/bronx-v0.json";
    }

    std::string Describe(const std::vector<LayoutError>& errors)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + FormatLayoutError("bronx-v0.json", error);
        return text;
    }

    std::vector<TileCoordsXY> TilesOf(const LayoutPen& pen)
    {
        std::vector<TileCoordsXY> tiles;
        for (const auto& rect : pen.rects)
            for (int32_t y = rect.y0; y <= rect.y1; y++)
                for (int32_t x = rect.x0; x <= rect.x1; x++)
                    tiles.emplace_back(x, y);
        std::sort(tiles.begin(), tiles.end(), TileOrder{});
        tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
        return tiles;
    }

    bool HasPathEdge(const TileCoordsXY& tile, Direction direction)
    {
        for (const auto* path : TileElementsView<PathElement>(tile))
            if ((path->getEdges() & (1u << direction)) != 0)
                return true;
        return false;
    }

    bool HasPath(const TileCoordsXY& tile)
    {
        for ([[maybe_unused]] const auto* path : TileElementsView<PathElement>(tile))
            return true;
        return false;
    }

    // Direction: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
    TileCoordsXY Across(const TileCoordsXY& tile, Direction edge)
    {
        constexpr TileCoordsXY kStep[4] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };
        return { tile.x + kStep[edge].x, tile.y + kStep[edge].y };
    }

    // Every path tile joined to `start` by path edges.
    std::set<std::pair<int32_t, int32_t>> ReachablePath(const TileCoordsXY& start)
    {
        std::set<std::pair<int32_t, int32_t>> seen{ { start.x, start.y } };
        std::vector<TileCoordsXY> open{ start };
        while (!open.empty())
        {
            const auto tile = open.back();
            open.pop_back();
            for (Direction edge = 0; edge < 4; edge++)
            {
                if (!HasPathEdge(tile, edge))
                    continue;
                const auto next = Across(tile, edge);
                if (HasPath(next) && seen.insert({ next.x, next.y }).second)
                    open.push_back(next);
            }
        }
        return seen;
    }
} // namespace

class ZooReplica : public ZooTestFixture
{
};

TEST_F(ZooReplica, BronxV0BuildsEveryPenEnclosedAndEveryGateReachable)
{
    const auto parsed = ParseLayoutFile(ReplicaPath());
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed.errors);
    const auto objectErrors = CheckLayoutObjects(parsed.layout, context->GetObjectRepository());
    ASSERT_TRUE(objectErrors.empty()) << Describe(objectErrors);
    const auto& layout = parsed.layout;
    ASSERT_GE(layout.pens.size(), kMinPens);

    const auto start = Clock::now();
    const auto built = BuildLayoutPark(gameState(), *context, layout);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    std::printf("[ replica ] build %lld ms\n", static_cast<long long>(ms));

    // BuildLayoutPark has already detected every pen, empty ones too, as one enclosure of exactly its tiles (D-3706). The
    // registry only knows pens that hold animals, so those are checked again here.
    tick(1);
    const auto& registry = GetZooState(gameState()).enclosures;
    size_t populated = 0;
    for (const auto& pen : layout.pens)
    {
        if (pen.animals.empty())
            continue;
        populated++;
        const auto tiles = TilesOf(pen);
        const auto id = registry.findByTile(tiles.front());
        ASSERT_TRUE(id.has_value()) << "no enclosure at " << tiles.front().x << "," << tiles.front().y;
        const auto* enclosure = registry.get(*id);
        ASSERT_NE(enclosure, nullptr);
        EXPECT_EQ(enclosure->tiles, tiles) << "the pen at " << tiles.front().x << "," << tiles.front().y
                                           << " must be one enclosure of exactly its tiles";
    }
    EXPECT_EQ(registry.all().size(), populated);
    EXPECT_GT(populated, 0u);

    // The path network: from the tile in front of the entrance, every gate has a path across it.
    ASSERT_TRUE(layout.entrance.has_value());
    const auto front = Across(layout.entrance->tile, layout.entrance->facing);
    ASSERT_TRUE(HasPath(front));
    const auto reached = ReachablePath(front);
    for (const auto& pen : layout.pens)
    {
        if (pen.door.has_value())
        {
            // A walk-through net pen (M26) has no gate: its path runs through, so the path network reaches it by that path.
            const auto tiles = TilesOf(pen);
            EXPECT_TRUE(std::any_of(tiles.begin(), tiles.end(), [&](const TileCoordsXY& t) { return reached.contains({ t.x, t.y }); }))
                << "no path from the entrance reaches the net pen at " << tiles.front().x << "," << tiles.front().y;
            continue;
        }
        ASSERT_TRUE(pen.gate.has_value()) << "a replica pen without a gate at " << pen.rects.front().x0 << ","
                                          << pen.rects.front().y0;
        const auto across = Across(pen.gate->tile, pen.gate->edge);
        EXPECT_TRUE(reached.contains({ across.x, across.y }))
            << "the gate at " << pen.gate->tile.x << "," << pen.gate->tile.y << " is not reached by the path network";
    }
    for (const auto& shop : layout.shops)
    {
        const auto path = Across(shop.tile, shop.facing);
        EXPECT_TRUE(reached.contains({ path.x, path.y }))
            << "the shop at " << shop.tile.x << "," << shop.tile.y << " faces a path the entrance cannot reach";
    }
}

// M25b (D-3714): pens follow the terrain, so some of the fence runs across slopes. The gate edge stays flat (a gate has no
// sloped frame), and no fence climbs more than the one step the sloped sprites cover.
TEST_F(ZooReplica, BronxV0PensStandOnSlopesWithFlatGatesAndOneStepFences)
{
    const auto parsed = ParseLayoutFile(ReplicaPath());
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed.errors);
    const auto built = BuildLayoutPark(gameState(), *context, parsed.layout);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    size_t hillsidePens = 0;
    for (const auto& pen : parsed.layout.pens)
    {
        const auto where = std::to_string(pen.rects.front().x0) + "," + std::to_string(pen.rects.front().y0);
        hillsidePens += SlopedFenceEdges(pen) > 0 ? 1 : 0;
        EXPECT_LE(SteepestFenceEdge(pen), 1) << "a fence of the pen at " << where << " climbs more than one step";
        if (pen.door.has_value())
            continue;
        ASSERT_TRUE(pen.gate.has_value());
        EXPECT_EQ(EdgeRiseSteps(pen.gate->tile, pen.gate->edge), 0) << "the gate of the pen at " << where << " is on a slope";
    }
    std::printf("[ replica ] %zu of %zu pens have a fence on a slope\n", hillsidePens, parsed.layout.pens.size());
    EXPECT_GE(hillsidePens, kMinHillsidePens) << "the replica should no longer be terraced flat";
}
