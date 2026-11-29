/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M29 (D-3778): a footprint is filled with large scenery pieces by a pure planner; a layout's footprints are checked at the
// boundary and name their JSON path.

#include "ZooTestFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/world/map_generator/HeightMap.hpp>
#include <openrct2/zoo/layout/Footprint.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <set>
#include <tuple>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    using Key = std::pair<int32_t, int32_t>;

    // Stock shapes: a 3x2 hall, a 2x2 block and a 4x4 ring (a courtyard with an empty middle), as offsets from the origin.
    const FootprintShape kHall{ { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 2, 0 }, { 2, 1 } };
    const FootprintShape kBlock{ { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 } };
    const FootprintShape kRing{ { 0, 0 }, { 1, 0 }, { 2, 0 }, { 3, 0 }, { 0, 1 }, { 3, 1 },
                                { 0, 2 }, { 3, 2 }, { 0, 3 }, { 1, 3 }, { 2, 3 }, { 3, 3 } };
    const std::vector<FootprintShape> kShapes{ kBlock, kHall, kRing };

    constexpr TileRect kRect{ 10, 4, 18, 11 }; // 9 x 8

    std::set<Key> Rotated(const FootprintPlacement& placement, const FootprintShape& shape, Direction facing)
    {
        std::set<Key> tiles;
        for (const auto& offset : shape)
        {
            const auto turned = CoordsXY{ offset.x, offset.y }.rotate(facing);
            tiles.insert({ placement.tile.x + static_cast<int32_t>(turned.x), placement.tile.y + static_cast<int32_t>(turned.y) });
        }
        return tiles;
    }

    std::set<Key> RectTiles(const TileRect& rect)
    {
        std::set<Key> tiles;
        for (int32_t y = rect.y0; y <= rect.y1; y++)
            for (int32_t x = rect.x0; x <= rect.x1; x++)
                tiles.insert({ x, y });
        return tiles;
    }

    // Every tile a plan covers, with a count of how often: a tile covered twice is an overlap.
    std::multiset<Key> Covered(const FootprintPlan& plan, Direction facing)
    {
        std::multiset<Key> covered;
        for (const auto& placement : plan.pieces)
            for (const auto& tile : Rotated(placement, kShapes[placement.piece], facing))
                covered.insert(tile);
        for (const auto& tile : plan.leftover)
            covered.insert({ tile.x, tile.y });
        return covered;
    }
} // namespace

TEST(ZooLayoutFootprint, PiecesTileTheRectWithoutOverlapOrOverhang)
{
    for (Direction facing = 0; facing < 4; facing++)
    {
        const auto plan = PlanFootprint(kRect, {}, kShapes, facing);

        ASSERT_FALSE(plan.pieces.empty()) << "facing " << int(facing);
        const auto covered = Covered(plan, facing);
        const auto expected = RectTiles(kRect);
        EXPECT_EQ(std::set<Key>(covered.begin(), covered.end()), expected) << "facing " << int(facing) << ": a piece overhangs";
        EXPECT_EQ(covered.size(), expected.size()) << "facing " << int(facing) << ": two pieces overlap";
    }
}

TEST(ZooLayoutFootprint, TheLargestPieceGoesDownFirstWhereverItFits)
{
    const auto plan = PlanFootprint(kRect, {}, kShapes, 0);

    ASSERT_FALSE(plan.pieces.empty());
    EXPECT_EQ(plan.pieces.front().piece, 2u) << "the 4x4 ring (12 tiles) beats the hall (6) and the block (4)";
    EXPECT_EQ(plan.pieces.front().tile, (TileCoordsXY{ kRect.x0, kRect.y0 }));
}

TEST(ZooLayoutFootprint, AHouseInsideIsLeftClear)
{
    std::vector<TileCoordsXY> house;
    for (int32_t y = 6; y <= 8; y++)
        for (int32_t x = 12; x <= 14; x++)
            house.emplace_back(x, y);

    const auto plan = PlanFootprint(kRect, house, kShapes, 0);

    const auto covered = Covered(plan, 0);
    for (const auto& tile : house)
        EXPECT_EQ(covered.count({ tile.x, tile.y }), 0u) << "the house tile " << tile.x << "," << tile.y << " was used";
    EXPECT_EQ(covered.size(), RectTiles(kRect).size() - house.size()) << "everything else is a piece or left over, once";
    EXPECT_FALSE(plan.pieces.empty());
}

TEST(ZooLayoutFootprint, LeftoverTilesAreWalledOnTheOuterEdge)
{
    // Blocks only, in a 5 x 3 rect: two blocks fit in the first two columns pairs, the last column and the third row are
    // left over.
    const std::vector<FootprintShape> blocks{ kBlock };
    const TileRect rect{ 10, 4, 14, 6 };

    const auto plan = PlanFootprint(rect, {}, blocks, 0);

    ASSERT_FALSE(plan.leftover.empty());
    std::vector<FootprintWall> expected;
    const std::pair<Direction, TileCoordsXY> sides[]{ { 0, { -1, 0 } }, { 1, { 0, 1 } }, { 2, { 1, 0 } }, { 3, { 0, -1 } } };
    for (const auto& tile : plan.leftover)
        for (const auto& [edge, step] : sides)
        {
            const TileCoordsXY far{ tile.x + step.x, tile.y + step.y };
            if (far.x < rect.x0 || far.x > rect.x1 || far.y < rect.y0 || far.y > rect.y1)
                expected.push_back({ tile, edge });
        }
    ASSERT_FALSE(expected.empty());
    auto walls = plan.walls;
    const auto order = [](const FootprintWall& a, const FootprintWall& b) {
        return std::tie(a.tile.y, a.tile.x, a.edge) < std::tie(b.tile.y, b.tile.x, b.edge);
    };
    std::sort(walls.begin(), walls.end(), order);
    std::sort(expected.begin(), expected.end(), order);
    EXPECT_EQ(walls, expected);
}

TEST(ZooLayoutFootprint, NoPiecesLeavesEverythingLeftOverAndWallsTheWholeBoundary)
{
    const TileRect rect{ 10, 4, 12, 5 }; // 3 x 2

    const auto plan = PlanFootprint(rect, {}, {}, 0);

    EXPECT_TRUE(plan.pieces.empty());
    EXPECT_EQ(plan.leftover.size(), 6u);
    EXPECT_EQ(plan.walls.size(), 2u * (3 + 2));
}

// ---- a layout's footprints ----
namespace
{
    json_t Base()
    {
        return json_t::parse(R"({ "schemaVersion": 1, "map": { "width": 32, "height": 32 },
          "paths": [ { "from": [2, 10], "to": [28, 10] } ] })");
    }

    json_t Footprint(json_t rect = { 14, 3, 20, 8 })
    {
        return { { "rect", std::move(rect) },
                 { "pieces", { "rct2.scenery_large.shs1", "rct2.scenery_large.sah" } },
                 { "wall", "rct2.scenery_wall.wallbrwn" },
                 { "facing", "south" } };
    }

    json_t WithFootprints(std::initializer_list<json_t> footprints)
    {
        auto doc = Base();
        doc["footprints"] = json_t::array();
        for (const auto& footprint : footprints)
            doc["footprints"].push_back(footprint);
        return doc;
    }

    json_t House()
    {
        return json_t::parse(R"({ "object": "zoo.ride.house_reptile", "tile": [8, 12], "facing": "north",
          "displays": [ { "kind": "terrarium", "species": [ { "id": "zoo.animal.giant_tortoise", "count": 2 } ] } ] })");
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

    void ExpectRefusedAt(const json_t& document, const std::string& path, const std::string& messagePart = {})
    {
        const auto parsed = Parse(document);
        EXPECT_TRUE(std::any_of(
            parsed.errors.begin(), parsed.errors.end(),
            [&](const LayoutError& e) { return e.path == path && e.message.find(messagePart) != std::string::npos; }))
            << "expected an error at " << path << " mentioning \"" << messagePart << "\", got:" << Describe(parsed);
    }
} // namespace

TEST(ZooLayoutParse, AFootprintIsReadWithItsPiecesWallAndFacing)
{
    const auto parsed = Parse(WithFootprints({ Footprint() }));

    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    ASSERT_EQ(parsed.layout.footprints.size(), 1u);
    const auto& footprint = parsed.layout.footprints.front();
    EXPECT_EQ(footprint.rect.x0, 14);
    EXPECT_EQ(footprint.rect.y1, 8);
    EXPECT_EQ(footprint.pieces, (std::vector<std::string>{ "rct2.scenery_large.shs1", "rct2.scenery_large.sah" }));
    EXPECT_EQ(footprint.wall, "rct2.scenery_wall.wallbrwn");
    EXPECT_EQ(footprint.facing, 1) << "south";
}

TEST(ZooLayoutParse, AFootprintMayNameItsColoursAsThreeRct2Indices)
{
    auto coloured = Footprint();
    coloured["colours"] = json_t::array({ 1, 2, 3 });
    const auto parsed = Parse(WithFootprints({ coloured }));
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    ASSERT_TRUE(parsed.layout.footprints.front().colours.has_value());
    EXPECT_EQ(*parsed.layout.footprints.front().colours, (std::array<uint8_t, 3>{ 1, 2, 3 }));

    const auto plain = Parse(WithFootprints({ Footprint() }));
    EXPECT_FALSE(plain.layout.footprints.front().colours.has_value()) << "neutral colours without the field";

    auto outOfRange = Footprint();
    outOfRange["colours"] = json_t::array({ 1, 32, 3 });
    ExpectRefusedAt(WithFootprints({ outOfRange }), "$.footprints[0].colours[1]");

    auto wrongCount = Footprint();
    wrongCount["colours"] = json_t::array({ 1, 2 });
    ExpectRefusedAt(WithFootprints({ wrongCount }), "$.footprints[0].colours");
}

TEST(ZooLayoutParse, AFootprintWallMayHaveItsOwnColoursCheckedLikeTheOthers)
{
    auto walled = Footprint();
    walled["colours"] = json_t::array({ 23, 2, 2 });
    walled["wallColours"] = json_t::array({ 22, 2, 2 });
    const auto parsed = Parse(WithFootprints({ walled }));
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    const auto& footprint = parsed.layout.footprints.front();
    ASSERT_TRUE(footprint.wallColours.has_value());
    EXPECT_EQ(*footprint.wallColours, (std::array<uint8_t, 3>{ 22, 2, 2 }));
    EXPECT_EQ(*footprint.colours, (std::array<uint8_t, 3>{ 23, 2, 2 })) << "the pieces keep their own";

    auto outOfRange = Footprint();
    outOfRange["wallColours"] = json_t::array({ 22, 2, 32 });
    ExpectRefusedAt(WithFootprints({ outOfRange }), "$.footprints[0].wallColours[2]");

    auto wrongCount = Footprint();
    wrongCount["wallColours"] = json_t::array({ 22 });
    ExpectRefusedAt(WithFootprints({ wrongCount }), "$.footprints[0].wallColours");
}

TEST(ZooLayoutParse, AFootprintNeedsPiecesAndHasAnOptionalWall)
{
    auto noPieces = Footprint();
    noPieces["pieces"] = json_t::array();
    ExpectRefusedAt(WithFootprints({ noPieces }), "$.footprints[0].pieces");

    auto noWall = Footprint();
    noWall.erase("wall");
    const auto parsed = Parse(WithFootprints({ noWall }));
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    EXPECT_TRUE(parsed.layout.footprints.front().wall.empty());
}

TEST(ZooLayoutParse, ASlopedOrBlockedFootprintNamesItsPath)
{
    // A hill: the footprint's east columns are on its flank.
    auto sloped = WithFootprints({ Footprint() });
    sloped["terrain"] = { { "regions", { { { "rect", { 18, 1, 30, 30 } }, { "raise", 2 } } } } };
    ExpectRefusedAt(sloped, "$.footprints[0].rect", "level");

    // A steep step is no better, whether its tiles read as sloped or as flat at two heights: a piece would float.
    auto stepped = WithFootprints({ Footprint() });
    stepped["terrain"] = { { "regions", { { { "rect", { 17, 1, 30, 30 } }, { "raise", 6 } } } } };
    ExpectRefusedAt(stepped, "$.footprints[0].rect");

    auto onPath = WithFootprints({ Footprint({ 14, 8, 20, 12 }) });
    ExpectRefusedAt(onPath, "$.footprints[0].rect", "$.paths[0]");

    auto onPen = WithFootprints({ Footprint() });
    onPen["pens"] = json_t::array({ { { "rects", { { 18, 6, 22, 9 } } }, { "barrier", "zoo.wall.fence_wood" } } });
    ExpectRefusedAt(onPen, "$.footprints[0].rect", "$.pens[0]");

    auto onShop = WithFootprints({ Footprint() });
    onShop["shops"] = json_t::array({ { { "object", "rct2.ride.burgb" }, { "tile", { 15, 5 } }, { "facing", "north" } } });
    ExpectRefusedAt(onShop, "$.footprints[0].rect", "$.shops[0]");

    auto onWater = WithFootprints({ Footprint() });
    onWater["terrain"] = { { "regions", { { { "rect", { 15, 4, 16, 5 } }, { "height", 10 } } } } };
    onWater["water"] = json_t::array({ { { "level", 12 }, { "rects", { { 15, 4, 16, 5 } } } } });
    ExpectRefusedAt(onWater, "$.footprints[0].rect", "$.water[0]");

    auto overlapping = WithFootprints({ Footprint(), Footprint({ 20, 6, 24, 9 }) });
    ExpectRefusedAt(overlapping, "$.footprints[1].rect", "$.footprints[0]");
}

TEST(ZooLayoutParse, AFootprintOnAnEntranceSideTileIsRefused)
{
    // The entrance is three tiles wide: the file names its centre (3,16), and (3,15) is one of its sides.
    auto doc = WithFootprints({ Footprint({ 2, 14, 4, 15 }) });
    doc["entrance"] = { { "tile", { 3, 16 } }, { "facing", "east" } };

    ExpectRefusedAt(doc, "$.footprints[0].rect", "$.entrance");
}

TEST(ZooLayoutParse, AHouseInsideAFootprintIsCarvedOutButItsDoorsMustBeOutside)
{
    auto doc = WithFootprints({ Footprint({ 6, 12, 12, 16 }) });
    doc["houses"] = json_t::array({ House() });
    const auto accepted = Parse(doc);
    EXPECT_TRUE(accepted.errors.empty()) << "the house (x 8..10, y 12..14) is inside, its doors at y 11 are outside"
                                         << Describe(accepted);
}

TEST(ZooLayoutParse, AHouseDoorInsideAFootprintIsRefused)
{
    auto doc = WithFootprints({ Footprint({ 6, 11, 12, 15 }) });
    doc["houses"] = json_t::array({ House() });

    ExpectRefusedAt(doc, "$.footprints[0].rect", "$.houses[0]");
}

class ZooLayoutFootprintObjects : public ZooTestFixture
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

TEST_F(ZooLayoutFootprintObjects, PiecesAreLargeSceneryAndTheWallIsAWall)
{
    EXPECT_TRUE(check(WithFootprints({ Footprint() })).empty());

    auto bad = Footprint();
    bad["pieces"] = { "rct2.scenery_small.tcf", "rct2.scenery_large.no_such" };
    bad["wall"] = "rct2.scenery_large.sah";
    const auto errors = check(WithFootprints({ bad }));
    EXPECT_TRUE(Has(errors, "$.footprints[0].pieces[0]")) << "a tree is no large scenery";
    EXPECT_TRUE(Has(errors, "$.footprints[0].pieces[1]"));
    EXPECT_TRUE(Has(errors, "$.footprints[0].wall")) << "a building is no wall";
}
