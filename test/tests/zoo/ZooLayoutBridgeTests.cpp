/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M29 (D-3776): a path with a `bridge` is a flat deck at a stated height. It is built over water or a dip, joins its
// landings at both ends, and is refused with its JSON path when it would not.

#include "LayoutReachability.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <string>
#include <unistd.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;
using OpenRCT2::World::MapGenerator::HeightMap;

namespace
{
    namespace fs = std::filesystem;

    constexpr int32_t kDeckHeight = 14;
    constexpr int32_t kLandHeight = 14;
    constexpr int32_t kStepUnits = 2;
    constexpr int32_t kRiverFrom = 12; // the river and its dip run x 12..14, north to south
    constexpr int32_t kRiverTo = 14;
    constexpr int32_t kRoadY = 16;

    json_t BridgePath(int32_t from, int32_t to, int32_t height)
    {
        return { { "from", { from, kRoadY } }, { "to", { to, kRoadY } }, { "bridge", { { "height", height } } } };
    }

    json_t Road(int32_t from, int32_t to)
    {
        return { { "from", { from, kRoadY } }, { "to", { to, kRoadY } } };
    }

    // A 32x32 park at height 14 with a river three tiles wide dug to 8 and flooded to 10, a road along y=16 that stops at
    // each bank, and a bridge deck at height 14 over the river between them.
    json_t RiverPark()
    {
        return json_t::parse(R"({
          "schemaVersion": 1, "map": { "width": 32, "height": 32 },
          "terrain": { "baseHeight": 14, "regions": [ { "rect": [12, 1, 14, 30], "height": 8 } ] },
          "water": [ { "level": 10, "rects": [[12, 1, 14, 30]] } ],
          "ownership": { "ownAll": true, "unown": [[1, 16, 2, 16]] },
          "entrance": { "tile": [3, 16], "facing": "east" },
          "paths": [ { "from": [1, 16], "to": [2, 16] }, { "from": [4, 16], "to": [11, 16] },
                     { "from": [15, 16], "to": [25, 16] },
                     { "from": [12, 16], "to": [14, 16], "bridge": { "height": 14 } } ],
          "peepSpawns": [ { "tile": [1, 16], "facing": "west" } ],
          "scenario": { "name": "Bridge Test", "details": "d", "category": "beginner",
                        "objective": { "kind": "animalsBy", "year": 2, "target": 4 } },
          "staff": { "zookeepers": 0 },
          "finances": { "cash": 5000.00, "loan": 0.00, "maxLoan": 5000.00 }, "entranceFee": 3.00 })");
    }

    ParsedLayout ParseOnly(const json_t& document)
    {
        return ParseLayout(document, "/layouts", [](const std::string&) -> HeightMap { throw std::runtime_error("no PNG"); });
    }

    std::string Describe(const std::vector<LayoutError>& errors)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + FormatLayoutError("test.json", error);
        return text;
    }

    bool HasError(const ParsedLayout& parsed, const std::string& path, const std::string& messagePart)
    {
        return std::any_of(parsed.errors.begin(), parsed.errors.end(), [&](const LayoutError& e) {
            return e.path == path && e.message.find(messagePart) != std::string::npos;
        });
    }

    void ExpectRefusedAt(const json_t& document, const std::string& path, const std::string& messagePart)
    {
        const auto parsed = ParseOnly(document);
        EXPECT_TRUE(HasError(parsed, path, messagePart)) << "expected \"" << messagePart << "\" at " << path << ", got:"
                                                          << Describe(parsed.errors);
    }

    // The road in `RiverPark` stops one tile short of the river on each side: the landings are (11,16) and (15,16).
    json_t WithPaths(json_t paths)
    {
        auto doc = RiverPark();
        doc["paths"] = std::move(paths);
        return doc;
    }

    int32_t HighestCorner(const SurfaceElement& surface)
    {
        int32_t highest = 0;
        for (int32_t corner = 0; corner < 4; corner++)
            highest = std::max(highest, static_cast<int32_t>(MapGetCornerHeight(surface.baseHeight, surface.getSlope(), corner)));
        return highest;
    }
} // namespace

class ZooLayoutBridge : public ZooTestFixture
{
protected:
    fs::path scratch() const
    {
        return fs::temp_directory_path() / ("zoo-layout-bridge-" + std::to_string(::getpid()));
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

    void buildRiverPark()
    {
        auto parsed = ParseOnly(RiverPark());
        ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed.errors);
        const auto objectErrors = CheckLayoutObjects(parsed.layout, context->GetObjectRepository());
        ASSERT_TRUE(objectErrors.empty()) << Describe(objectErrors);
        const auto built = BuildLayoutPark(gameState(), *context, parsed.layout);
        ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    }
};

TEST_F(ZooLayoutBridge, ABridgeOverARiverIsADeckAtItsHeight)
{
    buildRiverPark();

    const auto* upstream = MapGetSurfaceElementAt(TileCoordsXY{ 13, 10 });
    ASSERT_NE(upstream, nullptr);
    ASSERT_GT(upstream->getWaterHeight(), 0);
    for (int32_t x = kRiverFrom; x <= kRiverTo; x++)
    {
        const TileCoordsXY tile{ x, kRoadY };
        // One path element on the tile, flat, at the deck height: not laid on the ground.
        const auto nodes = PathNodesAt(tile);
        ASSERT_EQ(nodes.size(), 1u) << "tile " << x << "," << kRoadY;
        EXPECT_EQ(nodes.front().baseHeight, kDeckHeight) << "tile " << x << "," << kRoadY;
        for (const auto* path : TileElementsView<PathElement>(tile))
        {
            EXPECT_FALSE(path->isSloped());
            EXPECT_EQ(path->getBaseZ(), kDeckHeight * kCoordsZStep);
        }

        const auto* surface = MapGetSurfaceElementAt(tile);
        ASSERT_NE(surface, nullptr);
        EXPECT_LE(HighestCorner(*surface), kDeckHeight - kStepUnits) << "the ground under the deck at " << x << "," << kRoadY;
        // The river runs on under the deck at the level the rest of it has.
        EXPECT_EQ(surface->getWaterHeight(), upstream->getWaterHeight()) << "tile " << x << "," << kRoadY;
    }
    // The landings stay where the road put them: on the ground, at the deck's height.
    for (const int32_t x : { kRiverFrom - 1, kRiverTo + 1 })
    {
        const auto nodes = PathNodesAt({ x, kRoadY });
        ASSERT_EQ(nodes.size(), 1u);
        EXPECT_EQ(nodes.front().baseHeight, kLandHeight);
    }
}

TEST_F(ZooLayoutBridge, GuestsCanWalkFromLandingToLanding)
{
    buildRiverPark();

    const auto start = PathNodesAt({ 4, kRoadY });
    ASSERT_EQ(start.size(), 1u);
    const auto reached = ReachableFrom(start.front());
    for (int32_t x = kRiverFrom - 1; x <= kRiverTo + 1; x++)
        EXPECT_TRUE(reached.contains(PathNode{ { x, kRoadY }, kDeckHeight })) << "walking east, tile " << x << "," << kRoadY;
    EXPECT_TRUE(reached.contains(PathNode{ { 25, kRoadY }, kDeckHeight })) << "the far end of the road";

    // And back again, from the far bank.
    const auto back = ReachableFrom(PathNodesAt({ 25, kRoadY }).front());
    EXPECT_TRUE(back.contains(PathNode{ { 4, kRoadY }, kDeckHeight }));

    // A guest walks it: save the park and run one day with the invariants on.
    const auto layoutPath = (scratch() / "river.json").string();
    std::ofstream(layoutPath) << RiverPark().dump();
    const auto parkPath = (scratch() / "river.park").string();
    const auto errors = WriteLayoutPark(*context, layoutPath, parkPath);
    ASSERT_TRUE(errors.empty()) << Describe(errors);
    ZooSimConfig config;
    config.source = parkPath;
    config.days = 1;
    config.check = true;
    const auto result = RunZooSim(*context, config);
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_EQ(result.violationCount, 0u) << (result.violations.empty() ? "" : result.violations.front());
}

TEST_F(ZooLayoutBridge, ABridgeWithoutALandingNamesItsPathAndEnd)
{
    // The far road is gone, so nothing meets the deck east of the river.
    ExpectRefusedAt(
        WithPaths({ Road(1, 2), Road(4, 11), BridgePath(kRiverFrom, kRiverTo, kDeckHeight) }), "$.paths[2].bridge",
        "no landing at the to end (tile 15,16)");
    // And the near road is gone, so nothing meets it west of the river.
    ExpectRefusedAt(
        WithPaths({ Road(15, 25), BridgePath(kRiverFrom, kRiverTo, kDeckHeight) }), "$.paths[1].bridge",
        "no landing at the from end (tile 11,16)");
    // A landing at another height is no landing either.
    auto doc = RiverPark();
    doc["terrain"]["regions"].push_back({ { "rect", { 15, 10, 25, 20 } }, { "height", 10 } });
    ExpectRefusedAt(doc, "$.paths[3].bridge", "no landing at the to end (tile 15,16)");
}

TEST_F(ZooLayoutBridge, ABridgeOverAPenNamesThePen)
{
    // A dry dip with no water, and a pen standing in it under the deck.
    auto doc = RiverPark();
    doc["water"] = json_t::array();
    doc["pens"] = { { { "rects", { { 12, 12, 14, 20 } } }, { "barrier", "zoo.wall.fence_wood" } } };
    ExpectRefusedAt(doc, "$.paths[3].bridge", "$.pens[0]");
}

TEST_F(ZooLayoutBridge, ADeckWithoutOneStepClearanceIsRefused)
{
    // The deck starts a tile early, on the bank, which stands at the deck's own height.
    ExpectRefusedAt(
        WithPaths({ Road(1, 2), Road(4, 10), Road(15, 25), BridgePath(kRiverFrom - 1, kRiverTo, kDeckHeight) }), "$.paths[3].bridge",
        "clearance");

    // The deck is a step over the ground but the water comes up to it.
    auto flooded = RiverPark();
    flooded["water"] = { { { "level", kDeckHeight }, { "rects", { { kRiverFrom, 1, kRiverTo, 30 } } } } };
    ExpectRefusedAt(flooded, "$.paths[3].bridge", "water");
}

TEST_F(ZooLayoutBridge, ABridgeThatNeverLeavesTheGroundIsRefused)
{
    // All of it over level ground: a plain path would do.
    ExpectRefusedAt(
        WithPaths({ Road(1, 2), Road(4, 5), Road(10, 11), Road(15, 25), BridgePath(6, 9, kDeckHeight) }), "$.paths[4].bridge",
        "never leaves the ground");
}

// A ground path under the deck needs the deck's clearance above it (kPathClearance, 4 units), or the engine refuses the deck.
TEST_F(ZooLayoutBridge, ADeckOverAGroundPathNeedsFourUnitsOfHeadroom)
{
    // A dry dip with a ground path along x=13 across it. The dip is at 8 there, so the deck at 14 clears the path by 6.
    auto doc = RiverPark();
    doc["water"] = json_t::array();
    doc["paths"].push_back({ { "from", { 13, 10 } }, { "to", { 13, 22 } } });
    const auto fine = ParseOnly(doc);
    EXPECT_TRUE(fine.errors.empty()) << Describe(fine.errors);

    // A raised strip along x=13 puts that path at 12: only 2 units under the deck.
    doc["terrain"]["regions"].push_back({ { "rect", { 13, 1, 13, 30 } }, { "height", 12 } });
    ExpectRefusedAt(doc, "$.paths[3].bridge", "$.paths[4]");
}

TEST_F(ZooLayoutBridge, ADeckFourUnitsAboveAGroundPathIsBuilt)
{
    auto doc = RiverPark();
    doc["water"] = json_t::array();
    doc["paths"].push_back({ { "from", { 13, 10 } }, { "to", { 13, 22 } } });
    doc["terrain"]["regions"][0]["height"] = 10;
    auto parsed = ParseOnly(doc);
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed.errors);
    const auto built = BuildLayoutPark(gameState(), *context, parsed.layout);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    EXPECT_EQ(PathNodesAt({ 13, kRoadY }).size(), 2u) << "the ground path and the deck over it";
}
