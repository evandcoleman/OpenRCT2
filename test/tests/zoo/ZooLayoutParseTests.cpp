/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M25 (D-3700, D-3710): the layout file is read and checked at the boundary, and every problem names its JSON path.

#include "ZooTestFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/world/map_generator/HeightMap.hpp>
#include <openrct2/world/tile_element/Slope.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;
using OpenRCT2::World::MapGenerator::HeightMap;

namespace
{
    constexpr int32_t kSize = 32;
    constexpr const char* kDir = "/layouts";

    json_t Minimal()
    {
        return { { "schemaVersion", 1 }, { "map", { { "width", kSize }, { "height", kSize } } } };
    }

    json_t Pen(json_t rects)
    {
        return { { "rects", std::move(rects) }, { "barrier", "zoo.wall.fence_wood" } };
    }

    ParsedLayout Parse(const json_t& document, const HeightmapReader& reader = nullptr)
    {
        return ParseLayout(document, kDir, reader ? reader : [](const std::string&) -> HeightMap { throw std::runtime_error("no PNG"); });
    }

    bool HasError(const ParsedLayout& parsed, const std::string& path, const std::string& messagePart = {})
    {
        return std::any_of(parsed.errors.begin(), parsed.errors.end(), [&](const LayoutError& e) {
            return e.path == path && e.message.find(messagePart) != std::string::npos;
        });
    }

    std::string Describe(const ParsedLayout& parsed)
    {
        std::string text;
        for (const auto& error : parsed.errors)
            text += "\n  " + FormatLayoutError("test.json", error);
        return text;
    }

    // Asserts the document is refused with an error at `path`.
    void ExpectRefusedAt(const json_t& document, const std::string& path, const std::string& messagePart = {})
    {
        const auto parsed = Parse(document);
        EXPECT_TRUE(HasError(parsed, path, messagePart)) << "expected an error at " << path << ", got:" << Describe(parsed);
    }

    // A park with a flat 14 base and a plateau at x 8..30 that is two steps higher: its west edge (tile x = 7) is a
    // one-side ramp running east-west.
    json_t WithPlateau()
    {
        auto doc = Minimal();
        doc["terrain"] = { { "baseHeight", 14 }, { "regions", { { { "rect", { 8, 1, 30, 30 } }, { "raise", 2 } } } } };
        return doc;
    }

    json_t Full()
    {
        return json_t::parse(R"({
          "schemaVersion": 1, "seed": [11, 22], "map": { "width": 32, "height": 32 },
          "terrain": { "baseHeight": 14, "regions": [ { "rect": [20, 20, 24, 24], "height": 18 } ] },
          "water": [ { "level": 14, "rects": [[26, 2, 28, 10]] } ],
          "ownership": { "ownAll": true, "unown": [[1, 16, 2, 16]] },
          "entrance": { "tile": [3, 16], "facing": "east" },
          "paths": [ { "from": [1, 16], "to": [2, 16] }, { "from": [4, 16], "to": [25, 16], "queue": true } ],
          "peepSpawns": [ { "tile": [1, 16], "facing": "west" } ],
          "scenario": { "name": "Test Park", "details": "d", "category": "challenging",
                        "objective": { "kind": "avgWelfareBy", "year": 3, "target": 14, "welfare": 69 } },
          "unloadSpecies": ["zoo.animal.lion"], "objects": ["rct2.footpath_surface.queue_blue"],
          "sceneryGroups": ["rct2.scenery_group.scgpathx"],
          "pens": [ { "rects": [[8, 10, 11, 15], [12, 13, 14, 15]], "barrier": "zoo.wall.fence_steel",
              "gate": { "tile": [8, 15], "edge": "south", "object": "zoo.wall.fence_gate" },
              "surface": "rct2.terrain_surface.sand",
              "habitat": { "troughs": 1, "enrichment": 1, "foliage": 6, "ponds": 0 },
              "animals": [ { "species": "zoo.animal.zebra", "count": 2, "sex": "female" } ] },
            { "rects": [[16, 10, 23, 15]], "barrier": "zoo.wall.fence_wood",
              "pool": { "rects": [[17, 11, 18, 14]], "depth": 2, "glass": "north" },
              "animals": [ { "species": "zoo.animal.otter", "count": 3 } ] } ],
          "scenery": [ { "tile": [30, 20], "object": "zoo.scenery_small.tree", "facing": "north" } ],
          "pathAdditions": [ { "tile": [10, 16], "object": "zoo.footpath_addition.donation_box" } ],
          "shops": [ { "object": "rct2.ride.burgb", "tile": [12, 18], "facing": "north" } ],
          "staff": { "zookeepers": 1, "vets": 2 },
          "research": { "funding": "normal", "uninventedSceneryGroups": ["rct2.scenery_group.scgwater"],
            "steps": [ { "animals": { "invented": ["zoo.animal.flamingo"], "uninvented": [] } },
                       { "rides": { "invented": ["rct2.ride.mgr1"], "uninvented": ["zoo.ride.aquarium"] } } ] },
          "finances": { "cash": 500.00, "loan": 4000.00, "maxLoan": 4000.00 }, "entranceFee": 3.80,
          "open": true })");
    }
} // namespace

TEST(ZooLayoutParse, AMinimalLayoutParses)
{
    const auto parsed = Parse(Minimal());

    EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed);
    EXPECT_EQ(parsed.layout.width, kSize);
    EXPECT_EQ(parsed.layout.height, kSize);
    EXPECT_EQ(parsed.layout.terrain.baseHeight, kDefaultBaseHeight);
    EXPECT_EQ(parsed.layout.seed, kDefaultLayoutSeed);
    EXPECT_TRUE(parsed.layout.pens.empty());
    EXPECT_EQ(parsed.layout.settledTerrain.height.at({ 5, 5 }), kDefaultBaseHeight);
    EXPECT_EQ(parsed.layout.settledTerrain.slopeAt({ 5, 5 }), kTileSlopeFlat);
}

TEST(ZooLayoutParse, AFullLayoutReadsEveryField)
{
    const auto parsed = Parse(Full());
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    const auto& layout = parsed.layout;

    EXPECT_EQ(layout.seed, (std::array<uint32_t, 2>{ 11, 22 }));
    EXPECT_EQ(layout.settledTerrain.height.at({ 22, 22 }), 18);
    ASSERT_EQ(layout.water.size(), 1u);
    EXPECT_EQ(layout.water[0].level, 14);
    ASSERT_EQ(layout.unown.size(), 1u);
    ASSERT_EQ(layout.entrances.size(), 1u);
    EXPECT_EQ(layout.entrances.front().tile, TileCoordsXY(3, 16));
    EXPECT_EQ(layout.entrances.front().facing, 2);
    EXPECT_EQ(layout.entrances.front().path, "$.entrance");
    ASSERT_EQ(layout.paths.size(), 2u);
    EXPECT_TRUE(layout.paths[1].isQueue);
    EXPECT_EQ(layout.peepSpawns[0].facing, 0);
    ASSERT_TRUE(layout.scenario.has_value());
    EXPECT_EQ(layout.scenario->category, Scenario::Category::challenging);
    EXPECT_EQ(layout.scenario->objective, (ZooObjectiveSpec{ ZooObjectiveKind::avgWelfareBy, 3, 14, 69 }));
    ASSERT_EQ(layout.pens.size(), 2u);
    EXPECT_EQ(layout.pens[0].rects.size(), 2u);
    ASSERT_TRUE(layout.pens[0].gate.has_value());
    EXPECT_EQ(layout.pens[0].gate->tile, TileCoordsXY(8, 15));
    EXPECT_EQ(layout.pens[0].gate->edge, 1);
    EXPECT_EQ(layout.pens[0].habitat.foliage, 6u);
    ASSERT_EQ(layout.pens[0].animals.size(), 1u);
    EXPECT_EQ(layout.pens[0].animals[0].sex, AnimalSex::female);
    ASSERT_TRUE(layout.pens[1].pool.has_value());
    EXPECT_EQ(layout.pens[1].pool->depth, 2);
    EXPECT_EQ(layout.pens[1].pool->glass, std::optional<Direction>(3));
    EXPECT_EQ(layout.staff.vets, 2u);
    EXPECT_EQ(layout.research.funding, 2);
    ASSERT_EQ(layout.research.steps.size(), 2u);
    EXPECT_TRUE(layout.research.steps[0].isAnimals);
    EXPECT_FALSE(layout.research.steps[1].isAnimals);
    ASSERT_TRUE(layout.finances.has_value());
    EXPECT_EQ(layout.finances->cash, 500.00_GBP);
    EXPECT_EQ(layout.entranceFee, std::optional<money64>(3.80_GBP));
    EXPECT_TRUE(layout.isOpen);
}

TEST(ZooLayoutParse, UnknownKeyNamesItsPath)
{
    auto doc = Minimal();
    doc["pens"] = { Pen({ { 8, 10, 11, 15 } }) };
    doc["pens"][0]["habitat"] = { { "troughs", 1 }, { "bogus", 3 } };
    ExpectRefusedAt(doc, "$.pens[0].habitat.bogus", "unknown key");

    auto top = Minimal();
    top["nonsense"] = 1;
    ExpectRefusedAt(top, "$.nonsense", "unknown key");
}

TEST(ZooLayoutParse, WrongSchemaVersionIsRefused)
{
    auto doc = Minimal();
    doc["schemaVersion"] = 2;
    ExpectRefusedAt(doc, "$.schemaVersion");

    auto missing = Minimal();
    missing.erase("schemaVersion");
    ExpectRefusedAt(missing, "$.schemaVersion", "required");
}

// D-3790: `entrances` lists several park entrances; its errors name the item, and a layout uses one form or the other.
TEST(ZooLayoutParse, EntrancesListNamesItsItemsAndExcludesTheSingleForm)
{
    auto list = Minimal();
    list["entrances"] = json_t::parse(R"([ { "tile": [3, 16], "facing": "east" }, { "tile": [40, 5], "facing": "west" } ])");
    ExpectRefusedAt(list, "$.entrances[1].tile");

    auto both = Minimal();
    both["entrance"] = { { "tile", { 3, 16 } }, { "facing", "east" } };
    both["entrances"] = json_t::parse(R"([ { "tile": [20, 16], "facing": "west" } ])");
    ExpectRefusedAt(both, "$.entrances", "not both");
}

TEST(ZooLayoutParse, OutOfMapCoordinateNamesItsPath)
{
    auto entrance = Minimal();
    entrance["entrance"] = { { "tile", { 40, 5 } }, { "facing", "east" } };
    ExpectRefusedAt(entrance, "$.entrance.tile");

    auto rect = Minimal();
    rect["pens"] = { Pen({ { 8, 10, 11, 15 }, { 20, 20, 40, 22 } }) };
    ExpectRefusedAt(rect, "$.pens[0].rects[1]");

    auto reversed = Minimal();
    reversed["pens"] = { Pen({ { 11, 10, 8, 15 } }) };
    ExpectRefusedAt(reversed, "$.pens[0].rects[0]");
}

TEST(ZooLayoutParse, ABorderTileCannotBeEdited)
{
    auto region = Minimal();
    region["terrain"] = { { "regions", { { { "rect", { 0, 4, 3, 6 } }, { "raise", 2 } } } } };
    ExpectRefusedAt(region, "$.terrain.regions[0].rect", "border");

    auto pen = Minimal();
    pen["pens"] = { Pen({ { 1, 10, 4, 15 }, { 4, 15, 31, 15 } }) };
    ExpectRefusedAt(pen, "$.pens[0].rects[1]", "border");
}

TEST(ZooLayoutParse, OddOrOutOfRangeHeightIsRefused)
{
    auto base = Minimal();
    base["terrain"] = { { "baseHeight", 15 } };
    ExpectRefusedAt(base, "$.terrain.baseHeight", "even");

    auto high = Minimal();
    high["terrain"] = { { "baseHeight", 256 } };
    ExpectRefusedAt(high, "$.terrain.baseHeight");

    auto low = Minimal();
    low["terrain"] = { { "regions", { { { "rect", { 4, 4, 6, 6 } }, { "height", 0 } } } } };
    ExpectRefusedAt(low, "$.terrain.regions[0].height");

    auto raise = Minimal();
    raise["terrain"] = { { "regions", { { { "rect", { 4, 4, 6, 6 } }, { "raise", 3 } } } } };
    ExpectRefusedAt(raise, "$.terrain.regions[0].raise", "even");

    auto water = Minimal();
    water["water"] = { { { "level", 13 }, { "rects", { { 4, 4, 6, 6 } } } } };
    ExpectRefusedAt(water, "$.water[0].level", "even");
}

TEST(ZooLayoutParse, ARegionNeedsExactlyOneOfHeightAndRaise)
{
    auto both = Minimal();
    both["terrain"] = { { "regions", { { { "rect", { 4, 4, 6, 6 } }, { "raise", 2 }, { "height", 16 } } } } };
    ExpectRefusedAt(both, "$.terrain.regions[0]");

    auto neither = Minimal();
    neither["terrain"] = { { "regions", { { { "rect", { 4, 4, 6, 6 } } } } } };
    ExpectRefusedAt(neither, "$.terrain.regions[0]");
}

TEST(ZooLayoutParse, AMapBorderTakesItsInteriorNeighboursHeight)
{
    auto doc = Minimal();
    doc["terrain"] = { { "baseHeight", 14 }, { "regions", { { { "rect", { 1, 1, 3, 3 } }, { "raise", 4 } } } } };
    const auto parsed = Parse(doc);
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    const auto& terrain = parsed.layout.settledTerrain;

    // The raised corner of the map reaches the edge, and the border copies it, so the edge tiles form no slopes.
    EXPECT_EQ(terrain.height.at({ 0, 0 }), 18);
    EXPECT_EQ(terrain.height.at({ 0, 2 }), terrain.height.at({ 1, 2 }));
    EXPECT_EQ(terrain.height.at({ 2, 0 }), terrain.height.at({ 2, 1 }));
    EXPECT_EQ(terrain.slopeAt({ 1, 1 }), kTileSlopeFlat);
    EXPECT_EQ(terrain.slopeAt({ 1, 2 }), kTileSlopeFlat);
    // The inside edge of the raised block still slopes down to the base.
    EXPECT_NE(terrain.slopeAt({ 4, 2 }), kTileSlopeFlat);
}

TEST(ZooLayoutParse, AHeightmapSetsTheTerrainUnderItsOrigin)
{
    auto doc = Minimal();
    doc["terrain"] = { { "heightmap", { { "png", "hills/h.png" }, { "origin", { 5, 6 } }, { "low", 14 }, { "high", 24 } } } };
    HeightMap image(3, 2); // 3 wide, 2 tall
    image[{ 0, 0 }] = 0;
    image[{ 2, 0 }] = 255;
    std::string requested;
    const auto parsed = Parse(doc, [&](const std::string& path) {
        requested = path;
        return image;
    });
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);

    EXPECT_EQ(requested, std::string(kDir) + "/hills/h.png");
    // Pixel (x, y) lands on tile (origin.x + y, origin.y + x), as the map generator's orientation has it.
    const auto& height = parsed.layout.settledTerrain.height;
    EXPECT_EQ(height.at({ 5, 6 }), 14);
    EXPECT_EQ(height.at({ 5, 8 }), 24);
}

TEST(ZooLayoutParse, AHeightmapThatSpillsOverTheBorderIsRefused)
{
    auto doc = Minimal();
    doc["terrain"] = { { "heightmap", { { "png", "h.png" }, { "origin", { 1, 1 } }, { "low", 14 }, { "high", 24 } } } };
    HeightMap image(kSize, 4); // 32 columns reach x = 32 on the y axis
    const auto parsed = Parse(doc, [&](const std::string&) { return image; });
    EXPECT_TRUE(HasError(parsed, "$.terrain.heightmap", "outside")) << Describe(parsed);
}

TEST(ZooLayoutParse, HeightmapOutsideTheLayoutDirIsRefused)
{
    for (const char* png : { "../h.png", "/etc/h.png", "a/../../h.png", "..", "" })
    {
        auto doc = Minimal();
        doc["terrain"] = { { "heightmap", { { "png", png }, { "origin", { 1, 1 } }, { "low", 14 }, { "high", 24 } } } };
        bool isRead = false;
        const auto parsed = Parse(doc, [&](const std::string&) -> HeightMap {
            isRead = true;
            return HeightMap(2, 2);
        });
        EXPECT_TRUE(HasError(parsed, "$.terrain.heightmap.png")) << png << Describe(parsed);
        EXPECT_FALSE(isRead) << png << " must not be opened";
    }
}

TEST(ZooLayoutParse, AnUnreadableHeightmapNamesItsPath)
{
    auto doc = Minimal();
    doc["terrain"] = { { "heightmap", { { "png", "missing.png" }, { "origin", { 1, 1 } }, { "low", 14 }, { "high", 24 } } } };
    ExpectRefusedAt(doc, "$.terrain.heightmap.png", "no PNG");
}

TEST(ZooLayoutParse, AHeightmapReadsFromAnEmptyLayoutDir)
{
    // `zoo buildpark park.json` has no directory part; the heightmap is then relative to the working directory.
    auto doc = Minimal();
    doc["terrain"] = { { "heightmap", { { "png", "h.png" }, { "origin", { 1, 1 } }, { "low", 14 }, { "high", 24 } } } };
    std::string requested;
    const auto parsed = ParseLayout(doc, "", [&](const std::string& path) {
        requested = path;
        return HeightMap(2, 2);
    });
    EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed);
    EXPECT_FALSE(requested.empty());
    EXPECT_EQ(requested.substr(requested.size() - 5), "h.png");
}

TEST(ZooLayoutParse, ThePngReaderAcceptsABareFilenameWithAnEmptyLayoutDir)
{
    // A file next to the layout is inside its directory even when the directory is "". The file does not exist, so the
    // failure must be the open, not the containment check.
    try
    {
        PngHeightmapReader("")("no-such-heightmap.png");
        FAIL() << "the file does not exist";
    }
    catch (const std::exception& e)
    {
        EXPECT_EQ(std::string(e.what()).find("outside"), std::string::npos) << e.what();
    }
}

TEST(ZooLayoutParse, OverlappingPensNameBothPens)
{
    auto doc = Minimal();
    doc["pens"] = { Pen({ { 8, 10, 12, 15 } }), Pen({ { 20, 10, 24, 15 } }), Pen({ { 12, 14, 16, 18 } }) };
    const auto parsed = Parse(doc);

    const auto it = std::find_if(parsed.errors.begin(), parsed.errors.end(), [](const LayoutError& e) {
        return e.path == "$.pens[2].rects[0]";
    });
    ASSERT_NE(it, parsed.errors.end()) << Describe(parsed);
    EXPECT_NE(it->message.find("$.pens[0]"), std::string::npos) << it->message;
    EXPECT_NE(it->message.find("12,14"), std::string::npos) << "names the first shared tile: " << it->message;
}

TEST(ZooLayoutParse, APenOver32ASideOr1024TilesIsRefused)
{
    auto wide = Minimal();
    wide["map"] = { { "width", 64 }, { "height", 64 } };
    wide["pens"] = { Pen({ { 2, 2, 34, 4 } }) };
    ExpectRefusedAt(wide, "$.pens[0].rects[0]", "32");

    auto tall = Minimal();
    tall["map"] = { { "width", 64 }, { "height", 64 } };
    tall["pens"] = { Pen({ { 2, 2, 4, 34 } }) };
    ExpectRefusedAt(tall, "$.pens[0].rects[0]", "32");

    auto crowded = Minimal();
    crowded["map"] = { { "width", 64 }, { "height", 64 } };
    crowded["pens"] = { Pen({ { 2, 2, 33, 21 }, { 2, 22, 33, 41 } }) }; // two 32x20 rects: 1280 tiles
    ExpectRefusedAt(crowded, "$.pens[0]", "1024");

    auto atTheCap = Minimal();
    atTheCap["map"] = { { "width", 64 }, { "height", 64 } };
    atTheCap["pens"] = { Pen({ { 2, 2, 33, 33 } }) };
    const auto parsed = Parse(atTheCap);
    EXPECT_TRUE(parsed.errors.empty()) << "32x32 is the cap itself" << Describe(parsed);
}

TEST(ZooLayoutParse, AShapedPenMustBeConnected)
{
    auto doc = Minimal();
    doc["pens"] = { Pen({ { 4, 4, 8, 8 }, { 12, 12, 16, 16 } }) };
    ExpectRefusedAt(doc, "$.pens[0]", "connected");

    auto touchingAtACorner = Minimal();
    touchingAtACorner["pens"] = { Pen({ { 4, 4, 8, 8 }, { 9, 9, 12, 12 } }) };
    ExpectRefusedAt(touchingAtACorner, "$.pens[0]", "connected");

    auto joined = Minimal();
    joined["pens"] = { Pen({ { 4, 4, 8, 8 }, { 9, 6, 12, 8 } }) };
    const auto parsed = Parse(joined);
    EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed);
}

TEST(ZooLayoutParse, TheGateAndAnimalsLiveInTheFirstRect)
{
    auto doc = Minimal();
    doc["pens"] = { Pen({ { 4, 4, 8, 8 }, { 9, 6, 12, 8 } }) };
    doc["pens"][0]["gate"] = { { "tile", { 12, 7 } }, { "edge", "east" }, { "object", "zoo.wall.fence_gate" } };
    ExpectRefusedAt(doc, "$.pens[0].gate.tile", "first rect");

    auto edge = Minimal();
    edge["pens"] = { Pen({ { 4, 4, 8, 8 } }) };
    edge["pens"][0]["gate"] = { { "tile", { 5, 5 } }, { "edge", "east" }, { "object", "zoo.wall.fence_gate" } };
    ExpectRefusedAt(edge, "$.pens[0].gate.edge", "boundary");
}

TEST(ZooLayoutParse, APenMayCrossASlopeButItsGateEdgeMustBeFlat)
{
    // WithPlateau: tile x = 7 is a one-step ramp rising east, so its north and south edges slope and x 5..6 and 8.. are flat.
    // The pen's first rect spans the ramp.
    auto doc = WithPlateau();
    doc["pens"] = { Pen({ { 5, 4, 10, 8 } }) };
    const auto fenced = Parse(doc);
    EXPECT_TRUE(fenced.errors.empty()) << "a pen fenced across a slope is fine:" << Describe(fenced);

    auto flatGate = doc;
    flatGate["pens"][0]["gate"] = { { "tile", { 5, 4 } }, { "edge", "north" }, { "object", "zoo.wall.fence_gate" } };
    const auto flatParsed = Parse(flatGate);
    EXPECT_TRUE(flatParsed.errors.empty()) << Describe(flatParsed);

    auto ridgeGate = doc;
    ridgeGate["pens"][0]["gate"] = { { "tile", { 7, 4 } }, { "edge", "north" }, { "object", "zoo.wall.fence_gate" } };
    ExpectRefusedAt(ridgeGate, "$.pens[0].gate", "flat");

    auto southGate = doc;
    southGate["pens"][0]["gate"] = { { "tile", { 7, 8 } }, { "edge", "south" }, { "object", "zoo.wall.fence_gate" } };
    ExpectRefusedAt(southGate, "$.pens[0].gate", "flat");
}

TEST(ZooLayoutParse, APoolSitsInsideThePenAndGlassNeedsASingleRect)
{
    auto rim = Minimal();
    rim["pens"] = { Pen({ { 4, 4, 9, 9 } }) };
    rim["pens"][0]["pool"] = { { "rects", { { 4, 5, 5, 6 } } }, { "depth", 2 } };
    ExpectRefusedAt(rim, "$.pens[0].pool.rects[0]", "rim");

    auto glass = Minimal();
    glass["pens"] = { Pen({ { 4, 4, 9, 9 }, { 10, 6, 13, 9 } }) };
    glass["pens"][0]["pool"] = { { "rects", { { 5, 5, 6, 6 } } }, { "depth", 2 }, { "glass", "north" } };
    ExpectRefusedAt(glass, "$.pens[0].pool.glass", "single");

    auto inside = Minimal();
    inside["pens"] = { Pen({ { 4, 4, 9, 9 } }) };
    inside["pens"][0]["pool"] = { { "rects", { { 5, 5, 8, 8 } } }, { "depth", 2 }, { "glass", "north" } };
    const auto parsed = Parse(inside);
    EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed);
}

TEST(ZooLayoutParse, HabitatOverALimitIsRefusedNotClamped)
{
    auto troughs = Minimal();
    troughs["pens"] = { Pen({ { 4, 4, 9, 9 } }) };
    troughs["pens"][0]["habitat"] = { { "troughs", 3 } };
    ExpectRefusedAt(troughs, "$.pens[0].habitat.troughs");

    auto ponds = Minimal();
    ponds["pens"] = { Pen({ { 4, 4, 9, 9 } }) };
    ponds["pens"][0]["habitat"] = { { "ponds", 5 } }; // width 6 leaves 4
    ExpectRefusedAt(ponds, "$.pens[0].habitat.ponds");

    auto foliage = Minimal();
    foliage["pens"] = { Pen({ { 4, 4, 5, 5 } }) };
    foliage["pens"][0]["habitat"] = { { "foliage", 5 } }; // 4 tiles
    ExpectRefusedAt(foliage, "$.pens[0].habitat.foliage");
}

TEST(ZooLayoutParse, HabitatItemsOutsideThePenAreRefused)
{
    // LayOutPen puts troughs at max.x-1-i and enrichment at max.x-i on the first rect, so a narrow one pushes them out.
    auto trough = Minimal();
    trough["pens"] = { Pen({ { 8, 10, 8, 15 } }) }; // 1 wide: the trough would be at x = 7
    trough["pens"][0]["habitat"] = { { "troughs", 1 } };
    ExpectRefusedAt(trough, "$.pens[0].habitat.troughs", "outside");

    auto twoTroughs = Minimal();
    twoTroughs["pens"] = { Pen({ { 8, 10, 9, 15 } }) }; // 2 wide: the second trough would be at x = 7
    twoTroughs["pens"][0]["habitat"] = { { "troughs", 2 } };
    ExpectRefusedAt(twoTroughs, "$.pens[0].habitat.troughs", "outside");

    auto enrichment = Minimal();
    enrichment["pens"] = { Pen({ { 8, 10, 8, 15 } }) }; // 1 wide: the second item would be at x = 7
    enrichment["pens"][0]["habitat"] = { { "enrichment", 2 } };
    ExpectRefusedAt(enrichment, "$.pens[0].habitat.enrichment", "outside");

    // The first rect of a shaped pen counts, not the union: a narrow first rect is refused even beside a wide one.
    auto shaped = Minimal();
    shaped["pens"] = { Pen({ { 8, 10, 8, 15 }, { 9, 10, 14, 15 } }) };
    shaped["pens"][0]["habitat"] = { { "troughs", 1 } };
    ExpectRefusedAt(shaped, "$.pens[0].habitat.troughs", "outside");

    // Wide enough, and the same counts are fine.
    auto fits = Minimal();
    fits["pens"] = { Pen({ { 8, 10, 10, 15 } }) };
    fits["pens"][0]["habitat"] = { { "troughs", 2 }, { "enrichment", 2 } };
    const auto parsed = Parse(fits);
    EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed);
}

TEST(ZooLayoutParse, PathOrWaterInsideAPenIsRefused)
{
    auto path = Minimal();
    path["pens"] = { Pen({ { 8, 10, 12, 15 } }) };
    path["paths"] = { { { "from", { 4, 12 } }, { "to", { 20, 12 } } } };
    ExpectRefusedAt(path, "$.paths[0]", "$.pens[0]");

    auto water = Minimal();
    water["pens"] = { Pen({ { 8, 10, 12, 15 } }) };
    water["water"] = { { { "level", 16 }, { "rects", { { 6, 8, 10, 12 } } } } };
    ExpectRefusedAt(water, "$.water[0]", "$.pens[0]");

    // Water that stays below the ground floods nothing, so it touches nobody.
    auto dry = Minimal();
    dry["pens"] = { Pen({ { 8, 10, 12, 15 } }) };
    dry["water"] = { { { "level", 12 }, { "rects", { { 6, 8, 10, 12 } } } } };
    EXPECT_TRUE(Parse(dry).errors.empty());
}

TEST(ZooLayoutParse, WaterOverAPathIsRefused)
{
    auto doc = Minimal();
    doc["paths"] = { { { "from", { 4, 12 } }, { "to", { 20, 12 } } } };
    doc["water"] = { { { "level", 16 }, { "rects", { { 10, 8, 12, 14 } } } } };
    ExpectRefusedAt(doc, "$.water[0]", "$.paths[0]");
}

TEST(ZooLayoutParse, PathOnUnevenGroundIsRefused)
{
    // A one-tile hill: its neighbours are corner slopes, its diagonal neighbours are corner slopes too.
    auto hill = Minimal();
    hill["terrain"] = { { "regions", { { { "rect", { 10, 10, 10, 10 } }, { "raise", 2 } } } } };
    hill["paths"] = { { { "from", { 4, 11 } }, { "to", { 20, 11 } } } };
    ExpectRefusedAt(hill, "$.paths[0]", "uneven");

    // An L-shaped plateau two steps up leaves a diagonal (steep) slope in its inner corner at (4,4).
    auto steep = Minimal();
    steep["terrain"] = { { "regions",
                           { { { "rect", { 5, 3, 8, 8 } }, { "raise", 4 } }, { { "rect", { 3, 5, 8, 8 } }, { "raise", 4 } } } } };
    steep["paths"] = { { { "from", { 4, 4 } }, { "to", { 4, 4 } } } };
    ExpectRefusedAt(steep, "$.paths[0]", "steep");
}

TEST(ZooLayoutParse, ARampAlongTheRunIsAllowedAndOneAcrossItIsNot)
{
    auto along = WithPlateau();
    along["paths"] = { { { "from", { 2, 16 } }, { "to", { 14, 16 } } } };
    const auto parsed = Parse(along);
    EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed);

    auto across = WithPlateau();
    across["paths"] = { { { "from", { 7, 4 } }, { "to", { 7, 20 } } } };
    ExpectRefusedAt(across, "$.paths[0]", "across");
}

TEST(ZooLayoutParse, AnEntranceOrShopOnASlopeIsRefused)
{
    auto entrance = WithPlateau();
    entrance["entrance"] = { { "tile", { 7, 16 } }, { "facing", "east" } };
    ExpectRefusedAt(entrance, "$.entrance.tile", "flat");

    auto shop = WithPlateau();
    shop["shops"] = { { { "object", "rct2.ride.burgb" }, { "tile", { 7, 10 } }, { "facing", "north" } } };
    ExpectRefusedAt(shop, "$.shops[0].tile", "flat");

    auto steepShop = Minimal();
    steepShop["terrain"] = { { "regions",
                               { { { "rect", { 5, 3, 8, 8 } }, { "raise", 4 } }, { { "rect", { 3, 5, 8, 8 } }, { "raise", 4 } } } } };
    steepShop["shops"] = { { { "object", "rct2.ride.burgb" }, { "tile", { 4, 4 } }, { "facing", "north" } } };
    ExpectRefusedAt(steepShop, "$.shops[0].tile", "steep");
}

TEST(ZooLayoutParse, EveryErrorIsReportedNotJustTheFirst)
{
    auto doc = Minimal();
    doc["entrance"] = { { "tile", { 40, 5 } }, { "facing", "up" } };
    doc["terrain"] = { { "baseHeight", 15 }, { "bogus", 1 } };
    doc["pens"] = { Pen({ { 8, 10, 11, 15 } }) };
    doc["pens"][0]["animals"] = { { { "species", "zoo.animal.zebra" }, { "count", 0 } } };
    const auto parsed = Parse(doc);

    EXPECT_TRUE(HasError(parsed, "$.entrance.tile")) << Describe(parsed);
    EXPECT_TRUE(HasError(parsed, "$.entrance.facing"));
    EXPECT_TRUE(HasError(parsed, "$.terrain.baseHeight"));
    EXPECT_TRUE(HasError(parsed, "$.terrain.bogus"));
    EXPECT_TRUE(HasError(parsed, "$.pens[0].animals[0].count"));
}

TEST(ZooLayoutParse, ErrorsAreCappedAtFifty)
{
    auto doc = Minimal();
    json_t scenery = json_t::array();
    for (int i = 0; i < 80; i++)
        scenery.push_back({ { "tile", { 99, i } }, { "object", "zoo.scenery_small.tree" } });
    doc["scenery"] = scenery;
    const auto parsed = Parse(doc);
    EXPECT_EQ(parsed.errors.size(), kMaxLayoutErrors);
}

TEST(ZooLayoutParse, ErrorsFormatWithTheFileAndPath)
{
    EXPECT_EQ(
        FormatLayoutError("scale-160.json", { "$.pens[3].rects[0]", "overlaps $.pens[1] at tile 40,52" }),
        "scale-160.json: $.pens[3].rects[0]: overlaps $.pens[1] at tile 40,52");
}

TEST(ZooLayoutParse, TheFileReaderReportsAnUnreadableFileAsOneError)
{
    const auto parsed = ParseLayoutFile("/nonexistent/layout.json");
    ASSERT_EQ(parsed.errors.size(), 1u);
    EXPECT_EQ(parsed.errors[0].path, "$");
}

// The object pass needs the repository, so it runs in the zoo fixture.
class ZooLayoutObjects : public ZooTestFixture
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

TEST_F(ZooLayoutObjects, TheFullLayoutsObjectsAllExist)
{
    EXPECT_TRUE(check(Full()).empty());
}

TEST_F(ZooLayoutObjects, UnknownObjectIdNamesItsPath)
{
    auto doc = Full();
    doc["scenery"][0]["object"] = "zoo.scenery_small.no_such_thing";
    doc["pens"][0]["barrier"] = "zoo.wall.no_such_wall";
    doc["shops"][0]["object"] = "rct2.ride.no_such_ride";
    doc["pathAdditions"][0]["object"] = "zoo.footpath_addition.no_such";
    doc["objects"][0] = "rct2.nothing.here";
    doc["sceneryGroups"][0] = "rct2.scenery_group.no_such";
    const auto errors = check(doc);

    EXPECT_TRUE(Has(errors, "$.scenery[0].object"));
    EXPECT_TRUE(Has(errors, "$.pens[0].barrier"));
    EXPECT_TRUE(Has(errors, "$.shops[0].object"));
    EXPECT_TRUE(Has(errors, "$.pathAdditions[0].object"));
    EXPECT_TRUE(Has(errors, "$.objects[0]"));
    EXPECT_TRUE(Has(errors, "$.sceneryGroups[0]"));
}

TEST_F(ZooLayoutObjects, AnObjectOfTheWrongTypeIsRefused)
{
    auto doc = Full();
    doc["pens"][0]["barrier"] = "zoo.scenery_small.tree";       // a scenery, not a wall
    doc["scenery"][0]["object"] = "zoo.wall.fence_wood";         // a wall, not a small scenery
    doc["pens"][0]["surface"] = "zoo.wall.fence_steel";          // a wall, not a terrain surface
    const auto errors = check(doc);

    EXPECT_TRUE(Has(errors, "$.pens[0].barrier"));
    EXPECT_TRUE(Has(errors, "$.scenery[0].object"));
    EXPECT_TRUE(Has(errors, "$.pens[0].surface"));
}

TEST_F(ZooLayoutObjects, UnknownSpeciesNamesItsPath)
{
    auto doc = Full();
    doc["pens"][0]["animals"][0]["species"] = "zoo.animal.unicorn";
    doc["pens"][1]["animals"][0]["species"] = "zoo.wall.fence_wood"; // exists, but is no animal
    doc["unloadSpecies"][0] = "zoo.animal.dragon";
    doc["research"]["steps"][0]["animals"]["invented"][0] = "zoo.animal.griffin";
    const auto errors = check(doc);

    EXPECT_TRUE(Has(errors, "$.pens[0].animals[0].species"));
    EXPECT_TRUE(Has(errors, "$.pens[1].animals[0].species"));
    EXPECT_TRUE(Has(errors, "$.unloadSpecies[0]"));
    EXPECT_TRUE(Has(errors, "$.research.steps[0].animals.invented[0]"));
}

// M26 (D-3742): a house is a ride object of the aquarium type, and its theme says which display kinds it holds.
namespace
{
    json_t WithHouse(const char* object, const char* kind)
    {
        auto doc = Minimal();
        doc["paths"] = json_t::parse(R"([ { "from": [2, 10], "to": [28, 10] } ])");
        doc["houses"] = json_t::parse(
            std::string(R"([ { "object": ")") + object + R"(", "tile": [8, 12], "facing": "north",
              "displays": [ { "kind": ")" + kind + R"(", "species": [ { "id": "zoo.animal.giant_tortoise", "count": 1 } ] } ] } ])");
        return doc;
    }
} // namespace

TEST_F(ZooLayoutObjects, AHouseNeedsAnAquariumTypeRideObject)
{
    EXPECT_TRUE(check(WithHouse("zoo.ride.house_reptile", "terrarium")).empty());
    EXPECT_TRUE(check(WithHouse("zoo.ride.aquarium", "reef")).empty()) << "the aquarium is the aquarium theme";

    EXPECT_TRUE(Has(check(WithHouse("rct2.ride.mgr1", "reef")), "$.houses[0].object")) << "a carousel is no house";
    EXPECT_TRUE(Has(check(WithHouse("zoo.wall.fence_wood", "reef")), "$.houses[0].object")) << "a wall is no house";
    EXPECT_TRUE(Has(check(WithHouse("zoo.ride.no_such_house", "reef")), "$.houses[0].object"));
}

TEST_F(ZooLayoutObjects, AHouseDisplayKindTheThemeRefusesNamesItsPath)
{
    const auto errors = check(WithHouse("zoo.ride.house_reptile", "reef")); // a reef is an aquarium tank

    EXPECT_TRUE(Has(errors, "$.houses[0].displays[0].kind"));
    const auto aquarium = check(WithHouse("zoo.ride.aquarium", "terrarium"));
    EXPECT_TRUE(Has(aquarium, "$.houses[0].displays[0].kind"));
}

TEST_F(ZooLayoutObjects, AHouseDisplaySpeciesMustBeASpecies)
{
    auto doc = WithHouse("zoo.ride.house_reptile", "terrarium");
    doc["houses"][0]["displays"][0]["species"][0]["id"] = "zoo.wall.fence_wood";
    EXPECT_TRUE(Has(check(doc), "$.houses[0].displays[0].species[0].id"));
}

// M29 (D-3773, D-3774): polygons and credits are optional keys of schema v1.
TEST(ZooLayoutParse, APolygonOffTheMapOrWithUnder3VerticesNamesItsPath)
{
    const auto lake = [](json_t polygons) {
        auto doc = Minimal();
        doc["terrain"] = { { "baseHeight", 10 } };
        doc["water"] = { { { "level", 14 }, { "polygons", std::move(polygons) } } };
        return doc;
    };

    ExpectRefusedAt(lake({ { { 1, 1 }, { 5, 1 } } }), "$.water[0].polygons[0]", "3 vertices");
    ExpectRefusedAt(lake({ { { 4, 4 }, { 8, 4 }, { 8, 8 } }, { { 4, 4 }, { kSize + 1, 4 }, { 8, 8 } } }), "$.water[0].polygons[1][1]");
    ExpectRefusedAt(lake({ { { 4, 4 }, { 8, 4 }, { 8, -1 } } }), "$.water[0].polygons[0][2]");
    ExpectRefusedAt(lake({ { { 4, 4 }, { 8, 4 }, "x" } }), "$.water[0].polygons[0][2]");

    auto empty = Minimal();
    empty["water"] = { { { "level", 14 } } };
    ExpectRefusedAt(empty, "$.water[0]", "rectangle or polygon");

    // A vertex is a tile corner, so the far edge of the map (x = width) is on the map. The lake is dug, and its bank is at
    // the water level.
    auto edge = Minimal();
    edge["terrain"] = { { "baseHeight", 14 }, { "regions", { { { "rect", { 20, 20, kSize - 2, kSize - 2 } }, { "height", 10 } } } } };
    edge["water"] = { { { "level", 14 }, { "polygons", { { { 20, 20 }, { kSize, 20 }, { kSize, kSize }, { 20, kSize } } } } } };
    const auto atEdge = Parse(edge);
    EXPECT_TRUE(atEdge.errors.empty()) << Describe(atEdge);
    ASSERT_EQ(atEdge.layout.water.size(), 1u);
    EXPECT_EQ(atEdge.layout.water[0].polygons.size(), 1u);
}

TEST(ZooLayoutParse, PolygonLimitsAndRangesNameTheirPath)
{
    auto doc = Minimal();
    doc["terrain"] = { { "baseHeight", 10 } };
    const json_t triangle = { { 4, 4 }, { 8, 4 }, { 8, 8 } };

    json_t tooMany = json_t::array();
    for (int i = 0; i < 65; i++)
        tooMany.push_back(triangle);
    doc["water"] = { { { "level", 14 }, { "polygons", tooMany } } };
    ExpectRefusedAt(doc, "$.water[0].polygons", "at most 64");

    json_t longRing = json_t::array();
    for (int i = 0; i < 4097; i++)
        longRing.push_back(json_t::array({ 4 + i % 2, 4 + (i / 2) % 2 }));
    doc["water"] = { { { "level", 14 }, { "polygons", { longRing } } } };
    ExpectRefusedAt(doc, "$.water[0].polygons[0]", "at most 4096 vertices");

    doc["water"] = { { { "level", 14 }, { "polygons", { { { 4, 4 }, { 8, 4 }, { 99999999, 8 } } } } } };
    ExpectRefusedAt(doc, "$.water[0].polygons[0][2]", "out of range");
}

// M29: water stands at its level, so land beside a body that is lower than the level would sit under it.
TEST(ZooLayoutParse, ABankBelowTheWaterLevelIsRefused)
{
    auto doc = Minimal();
    doc["terrain"] = { { "baseHeight", 10 } };
    doc["water"] = { { { "level", 14 }, { "polygons", { { { 6, 6 }, { 12, 6 }, { 12, 12 }, { 6, 12 } } } } } };
    ExpectRefusedAt(doc, "$.water[0]", "below the water level");
    doc["water"][0]["shore"] = true;
    ExpectRefusedAt(doc, "$.water[0]", "below the water level");
}

TEST(ZooLayoutParse, CreditsAreKept)
{
    auto doc = Minimal();
    doc["credits"] = "Map data (c) OpenStreetMap contributors, ODbL";
    const auto parsed = Parse(doc);
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    EXPECT_EQ(parsed.layout.credits, "Map data (c) OpenStreetMap contributors, ODbL");

    auto wrong = Minimal();
    wrong["credits"] = 7;
    ExpectRefusedAt(wrong, "$.credits");
    EXPECT_TRUE(Parse(Minimal()).layout.credits.empty());
}
