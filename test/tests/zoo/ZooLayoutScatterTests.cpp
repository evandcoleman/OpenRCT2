/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M29 (D-3777): the scatter planner is pure, so most of these tests need no park; the rest read a layout's scatter blocks.

#include "ZooTestFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/world/map_generator/HeightMap.hpp>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <openrct2/zoo/layout/Scatter.h>
#include <set>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kSide = 12;
    constexpr uint32_t kSeed = 0xC0FFEE;

    std::vector<TileCoordsXY> Square(int32_t side = kSide)
    {
        std::vector<TileCoordsXY> tiles;
        for (int32_t y = 0; y < side; y++)
            for (int32_t x = 0; x < side; x++)
                tiles.emplace_back(x, y);
        return tiles;
    }

    const std::vector<ScatterObjectSpec> kTwoObjects{ { 3, false }, { 1, false } };

    struct Plan
    {
        std::vector<TileCoordsXY> tiles = Square();
        std::vector<ScatterObjectSpec> objects = kTwoObjects;
        double density = 0.5;
        uint32_t seed = kSeed;
        std::vector<TileCoordsXY> blocked;
        std::vector<TileCoordsXY> avoid;
        int32_t margin = 0;
        std::function<bool(const TileCoordsXY&)> isFlat = [](const TileCoordsXY&) { return true; };

        std::vector<ScatterItem> run() const
        {
            return PlanScatter({ tiles, objects, density, seed, blocked, avoid, margin, isFlat });
        }
    };

    std::set<std::pair<int32_t, int32_t>> TileSet(const std::vector<ScatterItem>& items)
    {
        std::set<std::pair<int32_t, int32_t>> set;
        for (const auto& item : items)
            set.insert({ item.tile.x, item.tile.y });
        return set;
    }
} // namespace

TEST(ZooLayoutScatter, TheSameSeedPlacesTheSameItems)
{
    const auto first = Plan{}.run();
    const auto second = Plan{}.run();

    EXPECT_FALSE(first.empty());
    EXPECT_EQ(first, second);
}

TEST(ZooLayoutScatter, AnotherSeedPlacesDifferentItems)
{
    Plan other;
    other.seed = kSeed + 1;

    EXPECT_NE(Plan{}.run(), other.run());
}

TEST(ZooLayoutScatter, NothingLandsOnAnAvoidedTileOrWithinItsMargin)
{
    Plan plan;
    plan.density = 1.0;
    plan.avoid = { { 5, 5 }, { 0, 11 } };
    plan.margin = 2;

    const auto items = plan.run();

    ASSERT_FALSE(items.empty());
    for (const auto& item : items)
    {
        const auto near = [&](const TileCoordsXY& centre) {
            return std::max(std::abs(item.tile.x - centre.x), std::abs(item.tile.y - centre.y)) <= plan.margin;
        };
        EXPECT_FALSE(near({ 5, 5 }) || near({ 0, 11 })) << item.tile.x << "," << item.tile.y;
    }
    // The margin is a square, so tiles just outside it are still filled.
    const auto tiles = TileSet(items);
    EXPECT_TRUE(tiles.contains({ 8, 5 }));
    EXPECT_TRUE(tiles.contains({ 5, 8 }));
}

TEST(ZooLayoutScatter, ABlockedTileGetsNothingAndItsNeighboursAreUntouched)
{
    Plan plan;
    plan.density = 1.0;
    plan.blocked = { { 5, 5 } };
    plan.margin = 3; // only `avoid` takes a margin

    const auto tiles = TileSet(plan.run());

    EXPECT_FALSE(tiles.contains({ 5, 5 }));
    EXPECT_TRUE(tiles.contains({ 5, 6 }));
    EXPECT_EQ(tiles.size(), static_cast<size_t>(kSide * kSide - 1));
}

TEST(ZooLayoutScatter, FlatOnlyObjectsSkipUnevenTiles)
{
    Plan plan;
    plan.density = 1.0;
    plan.objects = { { 1, true } };
    plan.isFlat = [](const TileCoordsXY& tile) { return tile.x < 6; };

    for (const auto& item : plan.run())
        EXPECT_LT(item.tile.x, 6) << "a flat-only object stood on an uneven tile";
    EXPECT_EQ(plan.run().size(), 6u * kSide);
}

TEST(ZooLayoutScatter, UnevenTilesStillGetTheObjectsThatCanStandOnThem)
{
    Plan plan;
    plan.density = 1.0;
    plan.objects = { { 1, true }, { 1, false } };
    plan.isFlat = [](const TileCoordsXY&) { return false; };

    const auto items = plan.run();

    EXPECT_EQ(items.size(), static_cast<size_t>(kSide * kSide));
    for (const auto& item : items)
        EXPECT_EQ(item.object, 1u);
}

TEST(ZooLayoutScatter, AZeroWeightObjectIsNeverPlaced)
{
    Plan plan;
    plan.density = 1.0;
    plan.objects = { { 0, false }, { 2, false } };

    const auto items = plan.run();

    ASSERT_FALSE(items.empty());
    for (const auto& item : items)
        EXPECT_EQ(item.object, 1u);
}

TEST(ZooLayoutScatter, DensityOneFillsEveryEligibleTile)
{
    Plan plan;
    plan.density = 1.0;

    const auto items = plan.run();

    EXPECT_EQ(items.size(), static_cast<size_t>(kSide * kSide));
    EXPECT_EQ(TileSet(items).size(), items.size()) << "one item per tile";
}

TEST(ZooLayoutScatter, TheWeightsShapeTheMix)
{
    Plan plan;
    plan.density = 1.0;
    plan.tiles = Square(40);
    plan.objects = { { 9, false }, { 1, false } };

    const auto items = plan.run();
    const auto heavy = std::count_if(items.begin(), items.end(), [](const ScatterItem& item) { return item.object == 0; });

    // 9:1 over 1600 draws; the bounds are far outside any plausible spread, so they only catch a missing weighting.
    EXPECT_GT(heavy, 1600 * 8 / 10);
    EXPECT_LT(heavy, 1600 * 99 / 100);
}

TEST(ZooLayoutScatter, AvoidingOneTileLeavesEveryOtherItemUnchanged)
{
    Plan plan;
    const auto before = plan.run();
    ASSERT_GT(before.size(), 10u);
    const auto avoided = before[before.size() / 2].tile;
    plan.avoid = { avoided };

    auto expected = before;
    std::erase_if(expected, [&](const ScatterItem& item) { return item.tile == avoided; });
    ASSERT_EQ(expected.size(), before.size() - 1);

    EXPECT_EQ(plan.run(), expected);
}

TEST(ZooLayoutScatter, ItemsComeBackRowMajorWhateverTheOrderOfTheRegion)
{
    Plan plan;
    plan.density = 1.0;
    const auto ordered = plan.run();
    ASSERT_GT(ordered.size(), 10u);
    std::reverse(plan.tiles.begin(), plan.tiles.end());

    EXPECT_EQ(plan.run(), ordered);
}

namespace
{
    constexpr int32_t kMapSize = 32;

    json_t Minimal()
    {
        return { { "schemaVersion", 1 }, { "map", { { "width", kMapSize }, { "height", kMapSize } } } };
    }

    json_t Pen(json_t rects)
    {
        return { { "rects", std::move(rects) }, { "barrier", "zoo.wall.fence_wood" } };
    }

    ParsedLayout Parse(const json_t& document)
    {
        return ParseLayout(document, "/layouts", [](const std::string&) -> OpenRCT2::World::MapGenerator::HeightMap {
            throw std::runtime_error("no PNG");
        });
    }

    std::string Describe(const ParsedLayout& parsed)
    {
        std::string text;
        for (const auto& error : parsed.errors)
            text += "\n  " + FormatLayoutError("test.json", error);
        return text;
    }

    void ExpectRefusedAt(const json_t& document, const std::string& path)
    {
        const auto parsed = Parse(document);
        EXPECT_TRUE(std::any_of(parsed.errors.begin(), parsed.errors.end(), [&](const LayoutError& e) { return e.path == path; }))
            << "expected an error at " << path << ", got:" << Describe(parsed);
    }
}

// ---- a layout's scatter blocks ----
namespace
{
    json_t Scatter(json_t overrides = json_t::object())
    {
        json_t scatter = { { "region", { { "rects", { { 14, 2, 29, 9 } } } } },
                           { "objects", { { { "id", "rct2.scenery_small.tcf" }, { "weight", 3 } } } },
                           { "density", 0.5 },
                           { "seed", 4000000000u } };
        scatter.update(overrides);
        auto doc = Minimal();
        doc["scatter"] = json_t::array({ scatter });
        return doc;
    }
} // namespace

TEST(ZooLayoutParse, AScatterIsReadWithItsDefaults)
{
    const auto parsed = Parse(Scatter());

    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    ASSERT_EQ(parsed.layout.scatter.size(), 1u);
    const auto& scatter = parsed.layout.scatter.front();
    EXPECT_EQ(scatter.rects.size(), 1u);
    EXPECT_EQ(scatter.spec.objects.front().id, "rct2.scenery_small.tcf");
    EXPECT_EQ(scatter.spec.objects.front().weight, 3u);
    EXPECT_EQ(scatter.spec.density, 0.5);
    EXPECT_EQ(scatter.spec.seed, 4000000000u);
    EXPECT_TRUE(scatter.avoid.paths && scatter.avoid.pens && scatter.avoid.houses && scatter.avoid.water
                && scatter.avoid.shops && scatter.avoid.footprints);
    EXPECT_EQ(scatter.avoid.margin, 0);
}

TEST(ZooLayoutParse, AScatterWithoutAWeightWeighsOne)
{
    auto doc = Scatter({ { "objects", { { { "id", "rct2.scenery_small.tcf" } } } } });
    const auto parsed = Parse(doc);

    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    EXPECT_EQ(parsed.layout.scatter.front().spec.objects.front().weight, 1u);
}

TEST(ZooLayoutParse, ABadScatterNamesItsPath)
{
    ExpectRefusedAt(Scatter({ { "density", 0 } }), "$.scatter[0].density");
    ExpectRefusedAt(Scatter({ { "density", 1.5 } }), "$.scatter[0].density");
    ExpectRefusedAt(Scatter({ { "seed", -1 } }), "$.scatter[0].seed");
    ExpectRefusedAt(Scatter({ { "seed", 4294967296ll } }), "$.scatter[0].seed");
    ExpectRefusedAt(Scatter({ { "objects", json_t::array() } }), "$.scatter[0].objects");
    ExpectRefusedAt(Scatter({ { "objects", { { { "id", "rct2.scenery_small.tcf" }, { "weight", 0 } } } } }), "$.scatter[0].objects");
    ExpectRefusedAt(Scatter({ { "objects", { { { "weight", 2 } } } } }), "$.scatter[0].objects[0].id");
    ExpectRefusedAt(Scatter({ { "region", { { "rects", json_t::array() } } } }), "$.scatter[0].region.rects");
    ExpectRefusedAt(Scatter({ { "region", { { "rects", { { 14, 2, 99, 9 } } } } } }), "$.scatter[0].region.rects[0]");
    ExpectRefusedAt(Scatter({ { "avoid", { { "margin", -1 } } } }), "$.scatter[0].avoid.margin");
    ExpectRefusedAt(Scatter({ { "avoid", { { "trees", true } } } }), "$.scatter[0].avoid.trees");
}

TEST(ZooLayoutParse, AScatterRegionMayBeAPolygon)
{
    const auto parsed = Parse(Scatter({ { "region", { { "polygon", { { 14, 2 }, { 30, 2 }, { 14, 10 } } } } } }));
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    const auto& scatter = parsed.layout.scatter.front();
    EXPECT_TRUE(scatter.rects.empty());
    ASSERT_TRUE(scatter.polygon.has_value());
    EXPECT_EQ(scatter.polygon->size(), 3u);

    ExpectRefusedAt(Scatter({ { "region", { { "polygon", { { 14, 2 }, { 30, 2 } } } } } }), "$.scatter[0].region.polygon");
    ExpectRefusedAt(Scatter({ { "region", { { "polygon", { { 14, 2 }, { 99, 2 }, { 14, 10 } } } } } }), "$.scatter[0].region.polygon[1]");
    ExpectRefusedAt(
        Scatter({ { "region", { { "polygon", { { 14, 2 }, { 30, 2 }, { 14, 10 } } }, { "rects", { { 14, 2, 29, 9 } } } } } }),
        "$.scatter[0].region");
    // A sliver that holds no tile centre plants nothing, which is a mistake in the file.
    ExpectRefusedAt(Scatter({ { "region", { { "polygon", { { 14, 2 }, { 15, 2 }, { 14, 3 } } } } } }), "$.scatter[0].region.polygon");
}

TEST(ZooLayoutParse, APenScatterNamesItsPath)
{
    auto doc = Minimal();
    auto pen = Pen({ { 8, 10, 11, 15 } });
    pen["scatter"] = { { "objects", { { { "id", "rct2.scenery_small.tcf" } } } }, { "density", 0.5 }, { "seed", 1 } };
    doc["pens"] = { pen };
    const auto parsed = Parse(doc);
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    ASSERT_TRUE(parsed.layout.pens.front().scatter.has_value());
    EXPECT_EQ(parsed.layout.pens.front().scatter->seed, 1u);

    doc["pens"][0]["scatter"]["density"] = 2;
    ExpectRefusedAt(doc, "$.pens[0].scatter.density");
}

class ZooLayoutScatterObjects : public ZooTestFixture
{
protected:
    std::vector<LayoutError> check(const json_t& document)
    {
        const auto parsed = Parse(document);
        EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed);
        return CheckLayoutObjects(parsed.layout, context->GetObjectRepository());
    }

    static bool Has(const std::vector<LayoutError>& errors, const std::string& path)
    {
        return std::any_of(errors.begin(), errors.end(), [&](const LayoutError& e) { return e.path == path; });
    }
};

TEST_F(ZooLayoutScatterObjects, AScatterObjectMustBeSmallScenery)
{
    auto doc = Scatter();
    EXPECT_TRUE(check(doc).empty());

    doc["scatter"][0]["objects"] = { { { "id", "zoo.wall.fence_wood" } }, { { "id", "rct2.scenery_small.no_such" } } };
    const auto errors = check(doc);
    EXPECT_TRUE(Has(errors, "$.scatter[0].objects[0].id")) << "a wall is no small scenery";
    EXPECT_TRUE(Has(errors, "$.scatter[0].objects[1].id"));

    auto pen = Scatter();
    pen["pens"] = { Pen({ { 8, 10, 11, 15 } }) };
    pen["pens"][0]["scatter"] = { { "objects", { { { "id", "rct2.scenery_large.scol" } } } }, { "density", 0.5 }, { "seed", 1 } };
    EXPECT_TRUE(Has(check(pen), "$.pens[0].scatter.objects[0].id"));
}
