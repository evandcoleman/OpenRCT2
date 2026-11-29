/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M25 (D-3711, D-3712): the 160x160 scale fixture (tools/zoo-layout/make_fixtures.py) builds, saves, reloads and keeps its
// animals housed. The fast test is the gate on every run; the 30-day run is long-test only.

#include "LayoutSlopeChecks.h"
#include "SaveReloadCheck.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <set>
#include <string>
#include <unistd.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    namespace fs = std::filesystem;
    using Clock = std::chrono::steady_clock;

    constexpr uint32_t kReloadTicks = 20;
    constexpr uint32_t kLongDays = 30;
    // The fixture's pens, as the generator writes them: about twenty, two at the 32x32 cap, one L-shaped, two pools.
    constexpr size_t kMinPens = 20;
    constexpr uint32_t kCapSide = 32;
    // Two pens stand on real hillsides, with their fence across the slope (M25b, D-3714).
    constexpr size_t kHillsidePens = 2;

    std::string FixturePath()
    {
        return std::string(ZOO_TEST_DATA_DIR) + "/layouts/scale-160.json";
    }

    int64_t Millis(Clock::time_point from, Clock::time_point to)
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(to - from).count();
    }

    std::string Describe(const std::vector<LayoutError>& errors)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + FormatLayoutError("scale-160.json", error);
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

    uint32_t PenAnimals(const LayoutPen& pen)
    {
        uint32_t total = 0;
        for (const auto& animals : pen.animals)
            total += animals.count;
        return total;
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

    // Every path tile joined to `start` by path edges (the engine's own connection flags, so a ramp counts).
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

class ZooLayoutScale : public ZooTestFixture
{
protected:
    fs::path scratch() const
    {
        return fs::temp_directory_path() / ("zoo-layout-scale-" + std::to_string(::getpid()));
    }

    void SetUp() override
    {
        ZooTestFixture::SetUp();
        fs::remove_all(scratch());
        fs::create_directories(scratch());
    }

    void TearDown() override
    {
        fs::remove_all(scratch());
        ZooTestFixture::TearDown();
    }
};

TEST_F(ZooLayoutScale, The160ParkBuildsSavesReloadsAndStaysHoused)
{
    const auto parsed = ParseLayoutFile(FixturePath());
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed.errors);
    const auto objectErrors = CheckLayoutObjects(parsed.layout, context->GetObjectRepository());
    ASSERT_TRUE(objectErrors.empty()) << Describe(objectErrors);
    const auto& layout = parsed.layout;
    ASSERT_GE(layout.pens.size(), kMinPens);

    const auto buildStart = Clock::now();
    const auto built = BuildLayoutPark(gameState(), *context, layout);
    const auto buildMs = Millis(buildStart, Clock::now());
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    std::printf("[ scale160 ] build %lld ms\n", static_cast<long long>(buildMs));

    // The fixture exercises what it claims to: pens at the cap, a shaped pen, pools behind glass.
    size_t cappedPens = 0;
    size_t shapedPens = 0;
    size_t glassPens = 0;
    for (const auto& pen : layout.pens)
    {
        const bool isCapped = std::any_of(pen.rects.begin(), pen.rects.end(), [](const TileRect& r) {
            return r.x1 - r.x0 + 1 == static_cast<int32_t>(kCapSide) && r.y1 - r.y0 + 1 == static_cast<int32_t>(kCapSide);
        });
        cappedPens += isCapped ? 1 : 0;
        shapedPens += pen.rects.size() > 1 ? 1 : 0;
        glassPens += pen.pool.has_value() && pen.pool->glass.has_value() ? 1 : 0;
    }
    EXPECT_EQ(cappedPens, 2u);
    EXPECT_GE(shapedPens, 1u);
    EXPECT_EQ(glassPens, 2u);

    // The hillside pens: the fence crosses a slope, no fence climbs more than one step, and every gate edge is flat.
    size_t hillsidePens = 0;
    for (const auto& pen : layout.pens)
    {
        hillsidePens += SlopedFenceEdges(pen) > 0 ? 1 : 0;
        EXPECT_LE(SteepestFenceEdge(pen), 1);
        ASSERT_TRUE(pen.gate.has_value());
        EXPECT_EQ(EdgeRiseSteps(pen.gate->tile, pen.gate->edge), 0);
    }
    EXPECT_EQ(hillsidePens, kHillsidePens);

    tick(1);
    const auto& registry = GetZooState(gameState()).enclosures;
    for (const auto& pen : layout.pens)
    {
        const auto tiles = TilesOf(pen);
        const auto id = registry.findByTile(tiles.front());
        ASSERT_TRUE(id.has_value()) << "no enclosure at " << tiles.front().x << "," << tiles.front().y;
        const auto* enclosure = registry.get(*id);
        ASSERT_NE(enclosure, nullptr);
        EXPECT_EQ(enclosure->tiles, tiles) << "the pen at " << tiles.front().x << "," << tiles.front().y
                                           << " must be one enclosure of exactly its tiles";
    }
    EXPECT_EQ(registry.all().size(), layout.pens.size());

    // The path network: from the path in front of the entrance, every gate has a path across it.
    ASSERT_EQ(layout.entrances.size(), 1u);
    const auto front = Across(layout.entrances.front().tile, layout.entrances.front().facing);
    ASSERT_TRUE(HasPath(front));
    const auto reached = ReachablePath(front);
    for (const auto& pen : layout.pens)
    {
        ASSERT_TRUE(pen.gate.has_value());
        const auto across = Across(pen.gate->tile, pen.gate->edge);
        EXPECT_TRUE(reached.contains({ across.x, across.y }))
            << "the gate at " << pen.gate->tile.x << "," << pen.gate->tile.y << " is not reached by the path network";
    }

    ExpectReloadMatchesUnbroken(*context, kReloadTicks);

    // Save, then load the saved park and run one day with the housing check on.
    const auto parkPath = (scratch() / "scale-160.park").string();
    const auto errors = WriteLayoutPark(*context, FixturePath(), parkPath);
    ASSERT_TRUE(errors.empty()) << Describe(errors);
    ZooSimConfig config;
    config.source = parkPath;
    config.days = 1;
    config.check = true;
    const auto result = RunZooSim(*context, config);
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_EQ(result.violationCount, 0u) << (result.violations.empty() ? "" : result.violations.front());
    ASSERT_FALSE(result.daily.empty());
    uint32_t expectedAnimals = 0;
    for (const auto& pen : layout.pens)
        expectedAnimals += PenAnimals(pen);
    EXPECT_EQ(result.daily.back().animals, expectedAnimals);
    EXPECT_EQ(result.daily.back().unhousedAnimals, 0u);
}

// The gate for D-3712: 30 days at scale, run only with ZOO_LONG_TESTS=1. Prints the build and per-day sim times.
class ZooLayoutScaleLong : public ZooLayoutScale
{
protected:
    void SetUp() override
    {
        const char* value = std::getenv("ZOO_LONG_TESTS");
        if (value == nullptr || std::string_view(value) != "1")
            GTEST_SKIP() << "the 160x160 thirty-day run needs ZOO_LONG_TESTS=1";
        ZooLayoutScale::SetUp();
    }

    void TearDown() override
    {
        if (context)
            ZooLayoutScale::TearDown();
    }
};

TEST_F(ZooLayoutScaleLong, ThirtyDaysStayHoused)
{
    const auto parkPath = (scratch() / "scale-160.park").string();
    const auto buildStart = Clock::now();
    const auto errors = WriteLayoutPark(*context, FixturePath(), parkPath);
    const auto buildMs = Millis(buildStart, Clock::now());
    ASSERT_TRUE(errors.empty()) << Describe(errors);
    std::printf("[ scale160 ] build and save %lld ms\n", static_cast<long long>(buildMs));

    ZooSimConfig config;
    config.source = parkPath;
    config.days = kLongDays;
    config.check = true;
    std::vector<int64_t> dayMs;
    auto dayStart = Clock::now();
    int32_t lastDay = -1;
    config.traceSink = [&](GameState_t& state) {
        const auto day = static_cast<int32_t>(state.date.GetDay());
        if (lastDay >= 0 && day != lastDay)
        {
            dayMs.push_back(Millis(dayStart, Clock::now()));
            dayStart = Clock::now();
        }
        lastDay = day;
    };
    const auto simStart = Clock::now();
    const auto result = RunZooSim(*context, config);
    const auto simMs = Millis(simStart, Clock::now());
    ASSERT_TRUE(result.success) << result.error;
    std::printf("[ scale160 ] %u days in %lld ms; ms per day:", kLongDays, static_cast<long long>(simMs));
    for (const auto ms : dayMs)
        std::printf(" %lld", static_cast<long long>(ms));
    std::printf("\n");

    EXPECT_EQ(result.violationCount, 0u) << (result.violations.empty() ? "" : result.violations.front());
    for (const auto& sample : result.daily)
        EXPECT_EQ(sample.unhousedAnimals, 0u) << "day " << sample.day;
}
