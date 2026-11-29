/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M25 (D-3706, D-3709, D-3710): a layout file builds a park through the builder, and a failure names its element.

#include "SaveReloadCheck.h"
#include "ZooParkChunks.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <gtest/gtest.h>
#include <set>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/world/tile_element/Slope.h>
#include <openrct2/world/tile_element/LargeSceneryElement.h>
#include <openrct2/world/tile_element/SmallSceneryElement.h>
#include <openrct2/world/tile_element/WallElement.h>
#include <openrct2/object/LargeSceneryEntry.h>
#include <openrct2/object/SmallSceneryEntry.h>
#include <openrct2/object/LargeSceneryObject.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumRide.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <openrct2/zoo/layout/Footprint.h>
#include <openrct2/zoo/layout/Scatter.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;


namespace
{
    // A small zoo: the spine path with its entrance, a keeper, and one capybara pen north of the spine.
    json_t BasePark()
    {
        return json_t::parse(R"({
          "schemaVersion": 1, "map": { "width": 32, "height": 32 },
          "ownership": { "ownAll": true, "unown": [[1, 16, 2, 16]] },
          "entrance": { "tile": [3, 16], "facing": "east" },
          "paths": [ { "from": [1, 16], "to": [2, 16] }, { "from": [4, 16], "to": [25, 16] } ],
          "peepSpawns": [ { "tile": [1, 16], "facing": "west" } ],
          "scenario": { "name": "Layout Test", "details": "d", "category": "beginner",
                        "objective": { "kind": "animalsBy", "year": 2, "target": 4 } },
          "pens": [ { "rects": [[8, 10, 11, 15]], "barrier": "zoo.wall.fence_wood",
                      "gate": { "tile": [8, 15], "edge": "south" },
                      "habitat": { "troughs": 1, "enrichment": 1, "foliage": 3 },
                      "animals": [ { "species": "zoo.animal.capybara", "count": 2 } ] } ],
          "staff": { "zookeepers": 1 },
          "finances": { "cash": 5000.00, "loan": 0.00, "maxLoan": 5000.00 }, "entranceFee": 3.00 })");
    }

    json_t LPen(const char* barrier = "zoo.wall.fence_wood")
    {
        return json_t::parse(
            R"({ "rects": [[14, 10, 17, 15], [18, 13, 20, 15]], "barrier": ")" + std::string(barrier)
            + R"(", "gate": { "tile": [14, 15], "edge": "south" },
                 "habitat": { "troughs": 1, "foliage": 5 },
                 "animals": [ { "species": "zoo.animal.capybara", "count": 2 } ] })");
    }

    std::string Describe(const std::vector<LayoutError>& errors)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + FormatLayoutError("test.json", error);
        return text;
    }
} // namespace

class ZooLayoutBuild : public ZooTestFixture
{
protected:
    ParkLayout parse(const json_t& document)
    {
        auto parsed = ParseLayout(document, "/layouts", [](const std::string&) -> World::MapGenerator::HeightMap {
            throw std::runtime_error("no PNG");
        });
        EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed.errors);
        const auto objectErrors = CheckLayoutObjects(parsed.layout, context->GetObjectRepository());
        EXPECT_TRUE(objectErrors.empty()) << Describe(objectErrors);
        return std::move(parsed.layout);
    }

    LayoutBuildResult build(const json_t& document)
    {
        return BuildLayoutPark(gameState(), *context, parse(document));
    }

    // The enclosure holding `tile`, once the registry has seen the park.
    const Enclosure* enclosureAt(const TileCoordsXY& tile)
    {
        const auto& registry = GetZooState(gameState()).enclosures;
        const auto id = registry.findByTile(tile);
        return id.has_value() ? registry.get(*id) : nullptr;
    }
};

// D-3790: a layout lists several park entrances, each with its own unowned approach and spawn. BasePark's west gate plus an
// east gate at the far end of the spine.
TEST_F(ZooLayoutBuild, TwoEntrancesBuildAndGuestsArriveThroughEach)
{
    // Each new guest takes a spawn at random: twelve leave both unused with chance 2^-11, and the seed is fixed anyway.
    constexpr int32_t kGuests = 12;
    // A guest crosses its two-tile approach and the gate well within this.
    constexpr uint32_t kWalkTicks = 400;
    const TileCoordsXY kGates[2] = { { 3, 16 }, { 26, 16 } };

    auto document = BasePark();
    document.erase("entrance");
    document["entrances"] = json_t::parse(R"([ { "tile": [3, 16], "facing": "east" }, { "tile": [26, 16], "facing": "west" } ])");
    document["ownership"]["unown"] = json_t::parse("[[1, 16, 2, 16], [27, 16, 28, 16]]");
    document["paths"].push_back(json_t::parse(R"({ "from": [27, 16], "to": [28, 16] })"));
    document["peepSpawns"].push_back(json_t::parse(R"({ "tile": [28, 16], "facing": "east" })"));
    const auto built = build(document);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    ASSERT_EQ(gameState().park.entrances.size(), 2u);
    ASSERT_EQ(gameState().peepSpawns.size(), 2u);

    for (int32_t i = 0; i < kGuests; i++)
        ASSERT_NE(Park::GenerateGuest(), nullptr);
    std::set<EntityId> through[2];
    for (uint32_t t = 0; t < kWalkTicks; t++)
    {
        tick(1);
        for (const auto* guest : EntityList<Guest>())
            for (size_t gate = 0; gate < 2; gate++)
                if (TileCoordsXY(CoordsXY{ guest->x, guest->y }) == kGates[gate])
                    through[gate].insert(guest->id);
    }
    EXPECT_GT(through[0].size(), 0u) << "no guest came in through the west gate";
    EXPECT_GT(through[1].size(), 0u) << "no guest came in through the east gate";
    EXPECT_EQ(through[0].size() + through[1].size(), static_cast<size_t>(kGuests)) << "every guest came in through one gate";
}

TEST_F(ZooLayoutBuild, AMinimalLayoutBuildsAnOpenPark)
{
    const auto built = build(BasePark());
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    EXPECT_TRUE(built.errorPath.empty());

    EXPECT_TRUE(gameState().park.flags.has(ParkFlag::parkOpen));
    EXPECT_EQ(gameState().mapSize.x, 32);
    EXPECT_EQ(gameState().scenarioOptions.name, "Layout Test");
    EXPECT_EQ(gameState().park.cash, 5000.00_GBP);
    EXPECT_EQ(countPathTiles(), 2u + 22u);
    EXPECT_NE(MapGetFirstElementAt(TileCoordsXY{ 3, 16 }), nullptr);
    tick(1);
    ASSERT_NE(enclosureAt({ 9, 12 }), nullptr) << "the pen's animals are housed";
}

TEST_F(ZooLayoutBuild, EveryPenIsOneEnclosureOfItsTiles)
{
    auto doc = BasePark();
    doc["pens"].push_back(LPen());
    const auto built = build(doc);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    tick(1);

    const auto layout = parse(doc);
    for (const auto& pen : layout.pens)
    {
        std::vector<TileCoordsXY> tiles;
        for (const auto& rect : pen.rects)
            for (int32_t y = rect.y0; y <= rect.y1; y++)
                for (int32_t x = rect.x0; x <= rect.x1; x++)
                    if (std::find(tiles.begin(), tiles.end(), TileCoordsXY{ x, y }) == tiles.end())
                        tiles.emplace_back(x, y);
        std::sort(tiles.begin(), tiles.end(), TileOrder{});

        const auto* enclosure = enclosureAt(tiles.front());
        ASSERT_NE(enclosure, nullptr);
        EXPECT_EQ(enclosure->tiles, tiles) << "the L-shaped pen is one enclosure of exactly its tiles";
    }
    EXPECT_EQ(GetZooState(gameState()).enclosures.all().size(), 2u);
}

TEST_F(ZooLayoutBuild, APenOnASlopeIsStillOneEnclosure)
{
    auto doc = BasePark();
    // The ground rises two steps east of x = 13: the pen at x 14..17 sits on the plateau, the first one on the low side.
    doc["terrain"] = { { "regions", { { { "rect", { 14, 1, 30, 30 } }, { "raise", 2 } } } } };
    doc["pens"].push_back(LPen());
    const auto built = build(doc);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    tick(1);

    const auto* enclosure = enclosureAt({ 15, 12 });
    ASSERT_NE(enclosure, nullptr);
    EXPECT_EQ(enclosure->tiles.size(), 4u * 6u + 3u * 3u);
}

TEST_F(ZooLayoutBuild, APenFencedAcrossASlopeIsOneEnclosureOfExactlyItsTiles)
{
    auto doc = BasePark();
    // The ground rises one step along x = 9/10: the pen (x 8..11, y 10..15) has a ramp column at x = 9, so its north and
    // south fence runs cross the slope. The gate (8,15) south sits on the flat low side.
    doc["terrain"] = { { "regions", { { { "rect", { 10, 1, 30, 30 } }, { "raise", 2 } } } } };
    const auto built = build(doc);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    tick(1);

    size_t slopedPenTiles = 0;
    for (int32_t y = 10; y <= 15; y++)
        for (int32_t x = 8; x <= 11; x++)
            slopedPenTiles += MapGetSurfaceElementAt(TileCoordsXY{ x, y })->getSlope() != kTileSlopeFlat ? 1 : 0;
    ASSERT_GT(slopedPenTiles, 0u) << "the fixture must put sloped ground inside the pen";

    std::vector<TileCoordsXY> tiles;
    for (int32_t y = 10; y <= 15; y++)
        for (int32_t x = 8; x <= 11; x++)
            tiles.emplace_back(x, y);
    std::sort(tiles.begin(), tiles.end(), TileOrder{});
    const auto* enclosure = enclosureAt(tiles.front());
    ASSERT_NE(enclosure, nullptr);
    EXPECT_EQ(enclosure->tiles, tiles);
}

TEST_F(ZooLayoutBuild, FoliageKeepsOffUnevenGroundInsideAPen)
{
    auto doc = BasePark();
    // A hill inside the pen: small scenery needs flat ground, so the foliage goes round it.
    doc["terrain"] = { { "regions", { { { "rect", { 9, 12, 10, 13 } }, { "raise", 4 } } } } };
    doc["pens"][0]["habitat"]["foliage"] = 6;
    const auto built = build(doc);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    size_t unevenTiles = 0;
    for (int32_t y = 10; y <= 15; y++)
        for (int32_t x = 8; x <= 11; x++)
            unevenTiles += MapGetSurfaceElementAt(TileCoordsXY{ x, y })->getSlope() != kTileSlopeFlat ? 1 : 0;
    EXPECT_GT(unevenTiles, 0u) << "the fixture must slope some tiles of the pen";
}

TEST_F(ZooLayoutBuild, AFoliageCountThatOnlyFitsOnUnevenGroundIsRefused)
{
    auto doc = BasePark();
    doc["terrain"] = { { "regions", { { { "rect", { 9, 12, 10, 13 } }, { "raise", 4 } } } } };
    doc["pens"][0]["habitat"]["foliage"] = 15; // fits the 24-tile pen on flat land (21 free); the hill's slopes leave fewer
    auto parsed = ParseLayout(doc, "/layouts", [](const std::string&) -> World::MapGenerator::HeightMap {
        throw std::runtime_error("no PNG");
    });
    ASSERT_FALSE(parsed.errors.empty());
    EXPECT_EQ(parsed.errors.front().path, "$.pens[0].habitat.foliage");
}

namespace
{
    constexpr const char* kTree = "rct2.scenery_small.tcf"; // slope-safe
    constexpr const char* kBed = "rct2.scenery_small.tg1";  // flat-only

    struct PlacedScenery
    {
        ObjectEntryIndex entry;
        Direction direction;
        uint8_t quadrant;

        bool operator==(const PlacedScenery&) const = default;
    };

    // Small scenery elements on `tile`, with the way they face and the quadrant they stand in.
    std::vector<PlacedScenery> PlacedOn(const TileCoordsXY& tile)
    {
        std::vector<PlacedScenery> placed;
        for (const auto* element : TileElementsView<SmallSceneryElement>(tile))
            placed.push_back({ element->getEntryIndex(), element->getDirection(), element->getSceneryQuadrant() });
        return placed;
    }

    // Small scenery elements on `tile` by object entry index.
    std::vector<ObjectEntryIndex> SceneryOn(const TileCoordsXY& tile)
    {
        std::vector<ObjectEntryIndex> entries;
        for (const auto* element : TileElementsView<SmallSceneryElement>(tile))
            entries.push_back(element->getEntryIndex());
        return entries;
    }
} // namespace

TEST_F(ZooLayoutBuild, ScatterBuildsExactlyThePlannedItems)
{
    auto doc = BasePark();
    // A hill in the north-east: its flanks are sloped, so the flat-only bed has to keep off them.
    doc["terrain"] = { { "regions", { { { "rect", { 20, 3, 24, 8 } }, { "raise", 2 } } } } };
    doc["scatter"] = json_t::parse(R"([ { "region": { "rects": [[14, 2, 29, 9]] },
        "objects": [ { "id": "rct2.scenery_small.tcf", "weight": 2 }, { "id": "rct2.scenery_small.tg1", "weight": 1 },
                     { "id": "rct2.scenery_small.tlc", "weight": 2 } ],
        "density": 0.5, "seed": 77 } ])");
    const auto parsed = parse(doc);
    const auto built = BuildLayoutPark(gameState(), *context, parsed);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    std::vector<TileCoordsXY> region;
    for (int32_t y = 2; y <= 9; y++)
        for (int32_t x = 14; x <= 29; x++)
            region.emplace_back(x, y);
    const std::vector<ScatterObjectSpec> specs{ { 2, false }, { 1, true }, { 2, false } };
    const auto isFlat = [&parsed](const TileCoordsXY& tile) { return parsed.settledTerrain.slopeAt(tile) == kTileSlopeFlat; };
    const auto planned = PlanScatter({ region, specs, 0.5, 77, {}, {}, 0, isFlat });
    ASSERT_GT(planned.size(), 10u);
    ASSERT_TRUE(std::any_of(planned.begin(), planned.end(), [&](const ScatterItem& item) { return item.object == 1; }));
    ASSERT_TRUE(std::any_of(planned.begin(), planned.end(), [&](const ScatterItem& item) { return item.object == 2 && item.quadrant != 0; }))
        << "the fixture must plant a quarter-tile object off quadrant 0";
    ASSERT_TRUE(std::any_of(region.begin(), region.end(), [&](const TileCoordsXY& tile) { return !isFlat(tile); }))
        << "the fixture must slope some of the region";

    auto& objects = context->GetObjectManager();
    const ObjectEntryIndex entries[]{ objects.GetLoadedObjectEntryIndex(kTree), objects.GetLoadedObjectEntryIndex(kBed),
                                      objects.GetLoadedObjectEntryIndex("rct2.scenery_small.tlc") };
    const auto isFullTile = [&](size_t object) {
        const auto* entry = static_cast<const SmallSceneryEntry*>(
            objects.GetLoadedObject(ObjectType::smallScenery, entries[object])->GetLegacyData());
        if (!entry->flags.has(SmallSceneryFlag::occupiesFullTile))
            EXPECT_FALSE(entry->flags.hasAny(
                SmallSceneryFlag::isDiagonal, SmallSceneryFlag::occupiesHalfTile, SmallSceneryFlag::occupiesThreeQuarters))
                << "a plain quarter-tile object keeps the planned quadrant";
        return entry->flags.has(SmallSceneryFlag::occupiesFullTile);
    };
    for (const auto& tile : region)
    {
        std::vector<PlacedScenery> expected;
        for (const auto& item : planned)
            if (item.tile == tile)
                expected.push_back({ entries[item.object], item.facing, static_cast<uint8_t>(isFullTile(item.object) ? 0 : item.quadrant) });
        EXPECT_EQ(PlacedOn(tile), expected) << tile.x << "," << tile.y;
    }
}

// M29 (D-3777): a polygon region plants on the tiles whose centres are inside it and nowhere else.
TEST_F(ZooLayoutBuild, AScatterPolygonPlantsExactlyItsRasterisedTiles)
{
    auto doc = BasePark();
    doc["scatter"] = json_t::parse(R"([ { "region": { "polygon": [[14, 2], [30, 2], [14, 10]] },
        "objects": [ { "id": "rct2.scenery_small.tcf" } ], "density": 1.0, "seed": 1 } ])");
    const auto built = BuildLayoutPark(gameState(), *context, parse(doc));
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    // The hypotenuse runs from (30,2) to (14,10): a centre (x+.5, y+.5) is inside when x + 2y <= 32 (never a tie).
    int32_t planted = 0;
    for (int32_t y = 1; y <= 12; y++)
    {
        for (int32_t x = 12; x <= 31; x++)
        {
            const bool isInside = x >= 14 && y >= 2 && x + 2 * y <= 32;
            EXPECT_EQ(!PlacedOn({ x, y }).empty(), isInside) << "tile " << x << "," << y;
            planted += isInside ? 1 : 0;
        }
    }
    EXPECT_GT(planted, 50);
}

TEST_F(ZooLayoutBuild, APenScatterFurnishesASlopedPen)
{
    auto doc = BasePark();
    // The ground rises one step along x = 9/10, so the pen (x 8..11, y 10..15) has a ramp column that the habitat's
    // flat-only foliage cannot use.
    doc["terrain"] = { { "regions", { { { "rect", { 10, 1, 30, 30 } }, { "raise", 2 } } } } };
    doc["pens"][0]["scatter"] = json_t::parse(R"({ "objects": [ { "id": "rct2.scenery_small.tcf" } ], "density": 1.0, "seed": 5 })");
    const auto parsed = parse(doc);
    const auto built = BuildLayoutPark(gameState(), *context, parsed);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    tick(1);

    const auto tree = context->GetObjectManager().GetLoadedObjectEntryIndex(kTree);
    size_t slopedTiles = 0;
    size_t slopedTrees = 0;
    for (int32_t y = 10; y <= 15; y++)
        for (int32_t x = 8; x <= 11; x++)
        {
            if (parsed.settledTerrain.slopeAt({ x, y }) == kTileSlopeFlat)
                continue;
            slopedTiles++;
            const auto here = SceneryOn({ x, y });
            slopedTrees += std::count(here.begin(), here.end(), tree) > 0 ? 1 : 0;
        }
    ASSERT_GT(slopedTiles, 0u) << "the fixture must put sloped ground inside the pen";
    EXPECT_EQ(slopedTrees, slopedTiles) << "every sloped tile of the pen carries a tree";

    // What the player sees: the habitat counts the trees as foliage (the pen's 3 flat-ground bushes come on top).
    const auto* enclosure = enclosureAt({ 9, 12 });
    ASSERT_NE(enclosure, nullptr);
    EXPECT_EQ(enclosure->tiles.size(), 4u * 6u) << "the pen is still one enclosure of exactly its tiles";
    const auto& habitats = GetZooState(gameState()).habitats;
    const auto habitat = std::find_if(habitats.begin(), habitats.end(), [&](const auto& h) { return h.id == enclosure->id; });
    ASSERT_NE(habitat, habitats.end());
    EXPECT_GE(habitat->foliageTiles, slopedTiles + 3u);
}

TEST_F(ZooLayoutBuild, AFootprintBuildsItsPiecesOnTheMap)
{
    constexpr TileRect kFootprint{ 16, 3, 22, 9 }; // 49 tiles: an odd count, so some are left over and walled
    constexpr Direction kFacing = 1;               // south: the pieces are turned
    const std::vector<std::string> pieces{ "rct2.scenery_large.shs1", "rct2.scenery_large.sah" };
    auto doc = BasePark();
    doc["footprints"] = json_t::parse(R"([ { "rect": [16, 3, 22, 9], "facing": "south",
        "pieces": ["rct2.scenery_large.shs1", "rct2.scenery_large.sah"], "wall": "rct2.scenery_wall.wallbrwn" } ])");
    const auto built = build(doc);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    // The pieces' shapes come from the loaded objects, so the expectation does not hard-code any stock geometry.
    auto& objects = context->GetObjectManager();
    std::vector<FootprintShape> shapes;
    std::vector<ObjectEntryIndex> entries;
    for (const auto& id : pieces)
    {
        entries.push_back(objects.GetLoadedObjectEntryIndex(id));
        const auto* entry = static_cast<const LargeSceneryEntry*>(
            objects.GetLoadedObject(ObjectType::largeScenery, entries.back())->GetLegacyData());
        FootprintShape shape;
        for (const auto& tile : entry->tiles)
            shape.emplace_back(tile.offset.x / kCoordsXYStep, tile.offset.y / kCoordsXYStep);
        shapes.push_back(std::move(shape));
    }
    const auto plan = PlanFootprint(kFootprint, {}, shapes, kFacing);
    ASSERT_FALSE(plan.pieces.empty());
    ASSERT_FALSE(plan.leftover.empty());

    std::map<std::pair<int32_t, int32_t>, ObjectEntryIndex> expected;
    for (const auto& placement : plan.pieces)
        for (const auto& offset : shapes[placement.piece])
        {
            const auto turned = CoordsXY{ offset.x, offset.y }.rotate(kFacing);
            expected[{ placement.tile.x + static_cast<int32_t>(turned.x), placement.tile.y + static_cast<int32_t>(turned.y) }]
                = entries[placement.piece];
        }
    size_t walls = 0;
    for (int32_t y = kFootprint.y0; y <= kFootprint.y1; y++)
        for (int32_t x = kFootprint.x0; x <= kFootprint.x1; x++)
        {
            const TileCoordsXY tile{ x, y };
            std::vector<ObjectEntryIndex> found;
            for (const auto* element : TileElementsView<LargeSceneryElement>(tile))
                found.push_back(element->getEntryIndex());
            const auto it = expected.find({ x, y });
            EXPECT_EQ(found, it != expected.end() ? std::vector<ObjectEntryIndex>{ it->second } : std::vector<ObjectEntryIndex>{})
                << x << "," << y;
            for (const auto* wall : TileElementsView<WallElement>(tile))
            {
                walls++;
                EXPECT_TRUE(std::find(plan.walls.begin(), plan.walls.end(), FootprintWall{ tile, wall->getDirection() }) != plan.walls.end())
                    << "an unplanned wall at " << x << "," << y << " edge " << int(wall->getDirection());
            }
        }
    EXPECT_EQ(walls, plan.walls.size()) << "every planned wall stands";
}

TEST_F(ZooLayoutBuild, APenScatterKeepsOffAWalkThroughPensPath)
{
    auto doc = BasePark();
    // A net pen across the spine path (y 16): its path tiles are not habitat, and a tree on one would break the build.
    doc["pens"].push_back(json_t::parse(R"({ "rects": [[14, 12, 17, 19]], "barrier": "zoo.wall.net",
        "door": { "object": "zoo.wall.net_door" },
        "scatter": { "objects": [ { "id": "rct2.scenery_small.tcf" } ], "density": 1.0, "seed": 9 } })"));
    const auto built = build(doc);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    const auto tree = context->GetObjectManager().GetLoadedObjectEntryIndex(kTree);
    for (int32_t y = 12; y <= 19; y++)
        for (int32_t x = 14; x <= 17; x++)
        {
            const auto here = SceneryOn({ x, y });
            EXPECT_EQ(std::count(here.begin(), here.end(), tree), y == 16 ? 0 : 1) << x << "," << y;
        }
}

TEST_F(ZooLayoutBuild, AScatterKeepsOffAFootprint)
{
    auto doc = BasePark();
    // The scatter is built first, so a tree on a footprint tile would make the piece placement fail.
    doc["footprints"] = json_t::parse(R"([ { "rect": [16, 3, 22, 9], "pieces": ["rct2.scenery_large.sah"] } ])");
    doc["scatter"] = json_t::parse(R"([ { "region": { "rects": [[14, 2, 25, 11]] },
        "objects": [ { "id": "rct2.scenery_small.tcf" } ], "density": 1.0, "seed": 3 } ])");
    const auto built = build(doc);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    const auto tree = context->GetObjectManager().GetLoadedObjectEntryIndex(kTree);
    for (int32_t y = 2; y <= 11; y++)
        for (int32_t x = 14; x <= 25; x++)
        {
            const bool isFootprint = x >= 16 && x <= 22 && y >= 3 && y <= 9;
            const auto here = SceneryOn({ x, y });
            EXPECT_EQ(std::count(here.begin(), here.end(), tree), isFootprint ? 0 : 1) << x << "," << y;
        }
}

TEST_F(ZooLayoutBuild, TerrainAndWaterReachTheMapTileForTile)
{
    auto doc = BasePark();
    doc["pens"] = json_t::array();
    doc["staff"] = { { "zookeepers", 0 } };
    doc["terrain"] = { { "regions",
                         { { { "rect", { 20, 3, 28, 9 } }, { "raise", 4 } }, { { "rect", { 5, 20, 12, 26 } }, { "height", 10 } } } } };
    doc["water"] = { { { "level", 12 }, { "rects", { { 4, 19, 13, 27 } } } } };
    const auto parsed = parse(doc);
    const auto built = BuildLayoutPark(gameState(), *context, parsed);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    bool hasWater = false;
    bool hasSlope = false;
    for (int32_t y = 1; y < 31; y++)
    {
        for (int32_t x = 1; x < 31; x++)
        {
            const TileCoordsXY tile{ x, y };
            const auto* surface = MapGetSurfaceElementAt(tile);
            ASSERT_NE(surface, nullptr);
            EXPECT_EQ(surface->baseHeight, parsed.settledTerrain.height.at(tile)) << x << "," << y;
            EXPECT_EQ(surface->getSlope(), parsed.settledTerrain.slopeAt(tile)) << x << "," << y;
            hasSlope |= surface->getSlope() != kTileSlopeFlat;
            const bool isInPond = x >= 5 && x <= 12 && y >= 20 && y <= 26;
            const bool isFlooded = surface->getWaterHeight() > 0;
            // Water at level 12 floods the tiles dug to 10 and nothing at 14 or above.
            if (isInPond)
                EXPECT_TRUE(isFlooded) << x << "," << y;
            else if (surface->baseHeight >= 12)
                EXPECT_FALSE(isFlooded) << x << "," << y;
            hasWater |= isFlooded;
        }
    }
    EXPECT_TRUE(hasWater);
    EXPECT_TRUE(hasSlope);
}

TEST_F(ZooLayoutBuild, AWaterExhibitPenGetsItsPoolAndGlass)
{
    auto doc = BasePark();
    doc["pens"] = json_t::parse(R"([ { "rects": [[8, 10, 11, 15]], "barrier": "zoo.wall.fence_wood",
        "gate": { "tile": [8, 15], "edge": "south" },
        "habitat": { "enrichment": 2 },
        "pool": { "rects": [[9, 11, 10, 14]], "depth": 2, "glass": "south" },
        "animals": [ { "species": "zoo.animal.otter", "count": 3 } ] } ])");
    const auto built = build(doc);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    for (int32_t y = 11; y <= 14; y++)
        for (int32_t x = 9; x <= 10; x++)
        {
            const auto* surface = MapGetSurfaceElementAt(TileCoordsXY{ x, y });
            ASSERT_NE(surface, nullptr);
            EXPECT_EQ(surface->baseHeight, 14 - 2 * 2) << "pool tile " << x << "," << y << " is dug two steps";
            EXPECT_GT(surface->getWaterHeight(), 0) << "pool tile " << x << "," << y << " holds water";
        }
    const auto region = DetectRegion(EnclosureMapView{}, { 9, 12 });
    ASSERT_TRUE(region.enclosed);
    EXPECT_EQ(region.kind, ExhibitKind::water) << "the glass side makes it a water exhibit";
}

TEST_F(ZooLayoutBuild, ABuildFailureNamesTheElementBeingBuilt)
{
    auto doc = BasePark();
    // A hippo needs a pool; in a dry pen the placement is refused.
    auto pen = LPen();
    pen["animals"] = json_t::parse(R"([ { "species": "zoo.animal.hippo", "count": 1 } ])");
    doc["pens"].push_back(pen);
    const auto built = build(doc);

    EXPECT_FALSE(built.success());
    EXPECT_EQ(built.errorPath, "$.pens[1].animals[0]");
    EXPECT_FALSE(built.park.error.empty());
}

TEST_F(ZooLayoutBuild, APenThatDoesNotReadBackAsAnEnclosureFailsWithItsPath)
{
    auto doc = BasePark();
    // No park land: the pen is fenced, but its flood fill reaches land the park does not own. With no animals in it
    // nothing else stops the build first, so only the read-back catches it.
    doc["ownership"]["ownAll"] = false;
    doc["pens"][0]["animals"] = json_t::array();
    const auto built = build(doc);

    EXPECT_FALSE(built.success());
    EXPECT_EQ(built.errorPath, "$.pens[0]");
    EXPECT_NE(built.park.error.find("not enclosed"), std::string::npos) << built.park.error;
}

class ZooLayoutWrite : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        _dir = fs::temp_directory_path() / ("zoo-layout-write-" + std::to_string(::getpid()));
        fs::remove_all(_dir);
        fs::create_directories(_dir);
    }

    void TearDown() override
    {
        fs::remove_all(_dir);
        ZooTestFixture::TearDown();
    }

    std::string write(const std::string& name, const json_t& document)
    {
        const auto path = (_dir / name).string();
        std::ofstream(path) << document.dump();
        return path;
    }

    std::string out(const std::string& name) const
    {
        return (_dir / name).string();
    }

    bool exists(const std::string& path) const
    {
        return fs::exists(path);
    }

    fs::path _dir;
};

TEST_F(ZooLayoutWrite, NoFileIsWrittenWhenValidationOrTheBuildFails)
{
    auto invalid = BasePark();
    invalid["pens"][0]["bogus"] = 1;
    const auto invalidErrors = WriteLayoutPark(*context, write("invalid.json", invalid), out("invalid.park"));
    ASSERT_FALSE(invalidErrors.empty());
    EXPECT_EQ(invalidErrors[0].path, "$.pens[0].bogus");
    EXPECT_FALSE(exists(out("invalid.park")));
    EXPECT_FALSE(exists(out("invalid.park.tmp")));

    auto unknownObject = BasePark();
    unknownObject["pens"][0]["barrier"] = "zoo.wall.not_there";
    const auto objectErrors = WriteLayoutPark(*context, write("object.json", unknownObject), out("object.park"));
    ASSERT_FALSE(objectErrors.empty());
    EXPECT_EQ(objectErrors[0].path, "$.pens[0].barrier");
    EXPECT_FALSE(exists(out("object.park")));

    auto failing = BasePark();
    failing["pens"][0]["animals"] = json_t::parse(R"([ { "species": "zoo.animal.hippo", "count": 1 } ])");
    const auto buildErrors = WriteLayoutPark(*context, write("build.json", failing), out("build.park"));
    ASSERT_EQ(buildErrors.size(), 1u);
    EXPECT_EQ(buildErrors[0].path, "$.pens[0].animals[0]");
    EXPECT_FALSE(exists(out("build.park")));
    EXPECT_FALSE(exists(out("build.park.tmp")));
}

TEST_F(ZooLayoutWrite, AValidLayoutIsSavedAsAWholePark)
{
    const auto errors = WriteLayoutPark(*context, write("good.json", BasePark()), out("good.park"));
    ASSERT_TRUE(errors.empty()) << Describe(errors);

    EXPECT_TRUE(exists(out("good.park")));
    EXPECT_FALSE(exists(out("good.park.tmp")));
    FileStream stream(out("good.park"), FileMode::open);
    EXPECT_FALSE(ParkChunks(stream).empty());
}

// M26 (D-3742..D-3744): the exhibit fixture, one house per theme, a dry-moat tiger pen, a water-moat zebra pen and a
// walk-through kookaburra aviary.
namespace
{
    std::string ExhibitFixturePath()
    {
        return std::string(ZOO_TEST_DATA_DIR) + "/layouts/m26-exhibits.json";
    }

    json_t ExhibitFixture()
    {
        return Json::ReadFromFile(ExhibitFixturePath());
    }

    constexpr TileCoordsXY kTigerPenTile{ 8, 25 };
    constexpr TileCoordsXY kZebraPenTile{ 20, 25 };
    constexpr TileCoordsXY kAviaryTile{ 31, 24 };
    constexpr int32_t kSpineY = 20;
    constexpr int32_t kServiceY = 30;
}

TEST_F(ZooLayoutBuild, EveryHouseThemeBuildsOpenWithItsDisplays)
{
    const auto doc = ExhibitFixture();
    const auto built = build(doc);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    ASSERT_EQ(built.park.rides.size(), doc["houses"].size());
    std::set<HouseTheme> themes;
    for (size_t i = 0; i < built.park.rides.size(); i++)
    {
        const auto* ride = GetRide(built.park.rides[i]);
        ASSERT_NE(ride, nullptr);
        EXPECT_EQ(ride->status, RideStatus::open) << doc["houses"][i]["object"];
        themes.insert(HouseThemeOf(*ride));
        const auto* record = GetZooState(gameState()).aquariums.find(ride->id);
        ASSERT_NE(record, nullptr) << doc["houses"][i]["object"];
        const auto& displays = doc["houses"][i]["displays"];
        ASSERT_EQ(record->tanks.size(), displays.size()) << doc["houses"][i]["object"];
        for (size_t d = 0; d < displays.size(); d++)
        {
            EXPECT_EQ(DisplayKindName(record->tanks[d].kind), displays[d]["kind"].get<std::string>());
            uint32_t stocked = 0;
            for (const auto& entry : record->tanks[d].stock)
                stocked += entry.count;
            uint32_t wanted = 0;
            for (const auto& species : displays[d].value("species", json_t::array()))
                wanted += species["count"].get<uint32_t>();
            EXPECT_EQ(stocked, wanted) << doc["houses"][i]["object"] << " display " << d;
        }
    }
    EXPECT_EQ(themes.size(), static_cast<size_t>(kHouseThemeCount)) << "one house of every theme";
}

// M28 (D-3763): a named house is renamed through the game's ride-rename action; an unnamed one keeps its default name.
TEST_F(ZooLayoutBuild, ANamedHouseIsRenamedAndAnUnnamedOneIsNot)
{
    auto doc = ExhibitFixture();
    ASSERT_GE(doc["houses"].size(), 2u);
    doc["houses"][0]["name"] = "World of Reptiles";
    doc["houses"][1].erase("name");
    const auto built = build(doc);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    const auto* named = GetRide(built.park.rides[0]);
    const auto* unnamed = GetRide(built.park.rides[1]);
    ASSERT_NE(named, nullptr);
    ASSERT_NE(unnamed, nullptr);
    EXPECT_EQ(named->customName, "World of Reptiles");
    EXPECT_TRUE(unnamed->customName.empty()) << "the default name stays";
    EXPECT_TRUE(Ride::nameExists("World of Reptiles", unnamed->id)) << "the engine sees the name as taken";
}

TEST_F(ZooLayoutBuild, AMoatPenIsHousedAndViewedAcrossTheMoat)
{
    const auto built = build(ExhibitFixture());
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    tick(1);

    for (const auto& [pen, moatRows] : { std::pair{ kTigerPenTile, 2 }, std::pair{ kZebraPenTile, 2 } })
    {
        const auto* enclosure = enclosureAt(pen);
        ASSERT_NE(enclosure, nullptr) << pen.x << "," << pen.y << " is housed";
        EXPECT_EQ(enclosure->kind, ExhibitKind::pen) << "a moat pen is never an aviary";
        EXPECT_EQ(enclosure->tiles.size(), 9u * 7u) << "the moat is outside the pen";
        const bool isViewedFromTheSpine = std::any_of(
            enclosure->viewEdges.begin(), enclosure->viewEdges.end(), [](const ViewEdge& e) { return e.pathTile.y == kSpineY; });
        EXPECT_TRUE(isViewedFromTheSpine) << "guests on the spine see it across " << moatRows << " moat tiles";
        EXPECT_TRUE(std::any_of(enclosure->gates.begin(), enclosure->gates.end(), [](const ViewEdge& e) {
            return e.pathTile.y == kServiceY;
        })) << "the keeper's gate is on the service path";
        ASSERT_TRUE(enclosure->feedPoint.has_value());
        EXPECT_EQ(enclosure->feedPoint->pathTile.y, kServiceY) << "keepers feed from the fenced side, never across the moat";
    }
}

TEST_F(ZooLayoutBuild, TheWalkThroughAviaryHoldsItsPath)
{
    const auto built = build(ExhibitFixture());
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    tick(1);

    const auto* enclosure = enclosureAt(kAviaryTile);
    ASSERT_NE(enclosure, nullptr);
    EXPECT_EQ(enclosure->kind, ExhibitKind::aviary);
    EXPECT_EQ(enclosure->interiorPaths.size(), 7u) << "the path runs the pen's seven rows";
    EXPECT_EQ(enclosure->tiles.size(), 9u * 7u);
}

TEST_F(ZooLayoutBuild, TheExhibitFixtureSavesReloadsAndStaysHoused)
{
    const auto built = build(ExhibitFixture());
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    tick(1);

    ExpectReloadMatchesUnbroken(*context, 20);

    const auto parkPath = (std::filesystem::temp_directory_path() / ("m26-exhibits-" + std::to_string(::getpid()) + ".park")).string();
    const auto errors = WriteLayoutPark(*context, ExhibitFixturePath(), parkPath);
    ASSERT_TRUE(errors.empty()) << Describe(errors);
    ZooSimConfig config;
    config.source = parkPath;
    config.days = 1;
    config.check = true;
    const auto result = RunZooSim(*context, config);
    std::filesystem::remove(parkPath);
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_EQ(result.violationCount, 0u) << (result.violations.empty() ? "" : result.violations.front());
    ASSERT_FALSE(result.daily.empty());
    EXPECT_EQ(result.daily.back().unhousedAnimals, 0u);
}

// Capture helper, not a check: with ZOO_M26_SWIM_CAPTURE=<dir> it builds the exhibit fixture, lets an otter loose on the
// pen side of the zebra pen's water moat and, every kCaptureEvery ticks of a bounded run, saves the park and appends the
// animal's position to <dir>/trace.csv. `openrct2-cli screenshot` in RCT2 mode turns the saves into the swimmer-crossing
// frames (a windowed capture, not a still). Skipped otherwise.
TEST_F(ZooLayoutBuild, WritesTheSwimmerCrossingCapture)
{
    const char* dir = std::getenv("ZOO_M26_SWIM_CAPTURE");
    if (dir == nullptr)
        GTEST_SKIP() << "set ZOO_M26_SWIM_CAPTURE to write the capture parks";
    constexpr int kCaptureEvery = 6;
    constexpr int kTicks = 1200;
    std::filesystem::create_directories(dir);
    const auto built = build(ExhibitFixture());
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    // The first tiger of the dry-moat pen (a tiger is a swimmer) is staged on the zebra pen's top row, beside the water moat,
    // before the first frame: the water moat does not hold a swimmer, so it is loose and may swim.
    Animal* tiger = nullptr;
    for (auto* animal : EntityList<Animal>())
    {
        if (tiger == nullptr || animal->id.ToUnderlying() < tiger->id.ToUnderlying())
            tiger = animal;
    }
    ASSERT_NE(tiger, nullptr);
    const CoordsXY stage = TileCoordsXY{ 22, 23 }.toCoordsXY() + CoordsXY{ 16, 16 };
    tiger->moveTo({ stage, TileElementHeight(stage) });
    std::ofstream trace(std::string(dir) + "/trace.csv");
    trace << "tick,id,species,state,x,y,z,tileX,tileY\n";
    for (int tickNo = 0; tickNo < kTicks; tickNo++)
    {
        tick(1);
        if (tickNo % kCaptureEvery != 0)
            continue;
        for (auto* animal : EntityList<Animal>())
        {
            trace << tickNo << ',' << animal->id.ToUnderlying() << ',' << static_cast<int>(animal->speciesIndex) << ',' << static_cast<int>(animal->state) << ',' << animal->x << ',' << animal->y << ',' << animal->z << ',' << (animal->x >> 5) << ','
                  << (animal->y >> 5) << '\n';
        }
        ParkFileExporter exporter;
        FileStream stream(std::string(dir) + "/f" + std::to_string(tickNo) + ".park", FileMode::write);
        exporter.Export(gameState(), stream, kParkFileSaveCompressionLevel);
    }
}

// M29 (D-3774, D-3775): a polygon lake with a smoothed shore reaches the map exactly as the file describes it.
namespace
{
    constexpr int32_t kLakeLevel = 12;

    // A concave L, written as corners: the 10x4 bar on top (tiles x 14..23, y 3..6) and the 6x4 stem under its west end
    // (tiles x 14..19, y 7..10). Hand-listed as rects so the expectation does not come from the rasteriser.
    json_t LakeLayout()
    {
        auto doc = BasePark();
        doc["pens"] = json_t::array();
        doc["staff"] = { { "zookeepers", 0 } };
        doc["water"] = { { { "level", kLakeLevel },
                           { "shore", true },
                           { "polygons", { { { 14, 3 }, { 24, 3 }, { 24, 7 }, { 20, 7 }, { 20, 11 }, { 14, 11 } } } } } };
        return doc;
    }

    bool isLakeTile(int32_t x, int32_t y)
    {
        return (x >= 14 && x <= 23 && y >= 3 && y <= 6) || (x >= 14 && x <= 19 && y >= 7 && y <= 10);
    }
} // namespace

TEST_F(ZooLayoutBuild, APolygonLakeFloodsExactlyItsRasterisedTiles)
{
    const auto built = BuildLayoutPark(gameState(), *context, parse(LakeLayout()));
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    std::set<int32_t> floodedHeights;
    int32_t floodedTiles = 0;
    for (int32_t y = 1; y < 31; y++)
    {
        for (int32_t x = 1; x < 31; x++)
        {
            const auto* surface = MapGetSurfaceElementAt(TileCoordsXY{ x, y });
            ASSERT_NE(surface, nullptr);
            const bool isFlooded = surface->getWaterHeight() > 0;
            EXPECT_EQ(isFlooded, isLakeTile(x, y)) << "tile " << x << "," << y;
            if (isFlooded)
            {
                floodedTiles++;
                floodedHeights.insert(surface->getWaterHeight());
            }
        }
    }
    EXPECT_EQ(floodedTiles, 10 * 4 + 6 * 4);
    EXPECT_EQ(floodedHeights.size(), 1u) << "one surface for the whole lake";
}

TEST_F(ZooLayoutBuild, ShoreTilesMeetTheirNeighboursAtEveryCorner)
{
    const auto built = BuildLayoutPark(gameState(), *context, parse(LakeLayout()));
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;

    // The height of every tile corner on the real map, by lattice point, over the lake and the ring of tiles round it.
    std::map<std::pair<int32_t, int32_t>, std::set<int32_t>> heightsAt;
    constexpr int32_t kDx[4] = { 1, 1, 0, 0 }; // N, E, S, W corner of a tile, as TileElementHeight places them
    constexpr int32_t kDy[4] = { 1, 0, 0, 1 };
    for (int32_t y = 1; y <= 12; y++)
    {
        for (int32_t x = 12; x <= 25; x++)
        {
            const auto* surface = MapGetSurfaceElementAt(TileCoordsXY{ x, y });
            ASSERT_NE(surface, nullptr);
            for (int32_t corner = 0; corner < 4; corner++)
                heightsAt[{ x + kDx[corner], y + kDy[corner] }].insert(
                    MapGetCornerHeight(surface->baseHeight, surface->getSlope(), corner));
        }
    }
    int32_t checkedPoints = 0;
    for (const auto& [point, heights] : heightsAt)
    {
        // Only points with all four tiles inside the window have all their corners recorded.
        if (point.first < 13 || point.first > 25 || point.second < 2 || point.second > 12)
            continue;
        checkedPoints++;
        EXPECT_EQ(heights.size(), 1u) << "lattice point " << point.first << "," << point.second << " has " << heights.size()
                                      << " heights";
    }
    EXPECT_GT(checkedPoints, 100);
}
