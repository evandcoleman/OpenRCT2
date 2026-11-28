/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FakeEnclosureMapView.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/scenery/WallPlaceAction.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/WallSceneryEntry.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/paint/Paint.h>
#include <openrct2/paint/PaintCallRecorder.h>
#include <openrct2/paint/tile_element/Paint.TileElement.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/Slope.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/world/tile_element/WallElement.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/enclosure/PlacementCheck.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/layout/TerrainGrid.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// M5 scope 6: pens on uneven ground (D-1411). M25b: every pen fence has sloped frames and is allowed on a sloped edge,
// so a fence line may run up a hillside. Gates and net doors stay flat only: PaintWallDoor has no slope frames.
namespace
{
    constexpr int32_t kLandStep = 2 * kCoordsZStep;
    constexpr std::string_view kEncounterKioskObject = "zoo.wall.encounter_kiosk";
    constexpr std::array<std::string_view, 8> kSlopedFences{
        "zoo.wall.fence_bamboo", kWoodFenceObject, "zoo.wall.fence_rope", kSteelFenceObject,
        "zoo.wall.fence_stone",  "zoo.wall.net",   kEncounterKioskObject, "zoo.wall.glass",
    };
    constexpr std::array<std::string_view, 2> kFlatOnlyDoors{ kGateObject, "zoo.wall.net_door" };
} // namespace

class ZooSlopedPen : public ZooTestFixture
{
protected:
    int32_t ground{};

    void buildFlat(const TileCoordsXY& lo, const TileCoordsXY& hi, bool fence = true)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll();
        if (fence)
            builder.fenceRect(lo, hi);
        const auto built = builder.finish();
        ASSERT_TRUE(built.success) << built.error;
        ground = MapGetSurfaceElementAt(TileCoordsXY{ 1, 1 })->getBaseZ();
    }

    // A one-step hill on (6,5) with its eight neighbours sloped up toward it: smooth ground.
    void raiseHill()
    {
        auto* top = MapGetSurfaceElementAt(TileCoordsXY{ 6, 5 });
        top->setBaseZ(ground + kLandStep);
        top->setClearanceZ(ground + kLandStep);
        const std::array<std::pair<TileCoordsXY, uint8_t>, 8> slopes{ {
            { { 5, 5 }, kTileSlopeNESideUp },
            { { 7, 5 }, kTileSlopeSWSideUp },
            { { 6, 6 }, kTileSlopeSESideUp },
            { { 6, 4 }, kTileSlopeNWSideUp },
            { { 5, 6 }, kTileSlopeECornerUp },
            { { 7, 6 }, kTileSlopeSCornerUp },
            { { 5, 4 }, kTileSlopeNCornerUp },
            { { 7, 4 }, kTileSlopeWCornerUp },
        } };
        for (const auto& [tile, slope] : slopes)
            MapGetSurfaceElementAt(tile)->setSlope(slope);
    }

    GameActions::Result placeWall(const TileCoordsXY& tile, Direction edge, std::string_view object)
    {
        auto& objects = context->GetObjectManager();
        if (objects.LoadObject(object) == nullptr)
            return GameActions::Result(GameActions::Status::invalidParameters, kStringIdNone, kStringIdNone);
        const GameActions::WallPlaceAction place(
            objects.GetLoadedObjectEntryIndex(object), { tile.toCoordsXY(), 0 }, edge, Drawing::Colour::black,
            Drawing::Colour::black, Drawing::Colour::black);
        gInUpdateCode = true;
        auto result = GameActions::Execute(&place, gameState());
        gInUpdateCode = false;
        return result;
    }
};

TEST_F(ZooSlopedPen, TheHillIsSmooth)
{
    // Guards the fixture: ground heights agree across every edge of the hill (no hidden cliff).
    buildFlat({ 3, 2 }, { 9, 8 });
    raiseHill();
    for (int32_t y = 3; y <= 7; y++)
        for (int32_t x = 4; x <= 8; x++)
            for (const CoordsXY step : { CoordsXY{ 1, 0 }, CoordsXY{ 0, 1 } })
            {
                const auto edge = TileCoordsXY{ x, y }.toCoordsXY() + CoordsXY{ step.x * 31, step.y * 31 } + CoordsXY{ 8, 8 };
                const auto a = TileElementHeight(edge);
                const auto b = TileElementHeight(edge + step);
                EXPECT_LE(std::abs(a - b), 1) << x << "," << y << " step " << step.x << "," << step.y;
            }
}

TEST_F(ZooSlopedPen, AHillInsideAFlatFenceLineIsOnePen)
{
    buildFlat({ 3, 2 }, { 9, 8 });
    raiseHill();
    const EnclosureMapView map;
    const auto region = DetectRegion(map, { 6, 5 });
    ASSERT_TRUE(region.enclosed);
    EXPECT_EQ(region.tiles.size(), 7u * 7u);
    const auto check = CheckAnimalPlacement(map, { 5, 4 });
    EXPECT_TRUE(check.enclosed);
    EXPECT_EQ(check.error, kStringIdNone);
}

TEST_F(ZooSlopedPen, AnimalsWalkOverTheHillWithoutJumps)
{
    buildFlat({ 3, 2 }, { 9, 8 });
    raiseHill();
    auto built = ScriptedParkBuilder(gameState(), *context).animal({ 6, 5 }).animal({ 4, 3 }).finish();
    ASSERT_TRUE(built.success) << built.error;

    std::vector<std::string> violations;
    std::map<EntityId, CoordsXYZ> previous;
    int32_t highest = ground;
    for (uint32_t t = 0; t < 4000; t++)
    {
        tick(1);
        for (const auto* animal : EntityList<Animal>())
        {
            const auto now = animal->getLocation();
            EXPECT_EQ(now.z, TileElementHeight(now)) << "off the ground at tick " << t;
            highest = std::max(highest, now.z);
            if (const auto it = previous.find(animal->id); it != previous.end())
            {
                const auto step = std::abs(now.x - it->second.x) + std::abs(now.y - it->second.y);
                if ((step > 2 || std::abs(now.z - it->second.z) > 2) && violations.size() < 5)
                    violations.push_back("tick " + std::to_string(t) + " moved " + std::to_string(step) + " rose "
                                         + std::to_string(now.z - it->second.z));
            }
            previous[animal->id] = now;
            ASSERT_TRUE(animal->isHoused()) << "tick " << t;
        }
    }
    EXPECT_TRUE(violations.empty()) << violations.front();
    EXPECT_GT(highest, ground) << "never walked on the hill: the check above proved nothing";
}

TEST_F(ZooSlopedPen, GatesRefuseASlopedEdgeSoThePenStaysOpen)
{
    buildFlat({ 3, 2 }, { 9, 8 });
    auto removed = ScriptedParkBuilder(gameState(), *context).removeFence({ 5, 8 }, kNorth).finish();
    ASSERT_TRUE(removed.success) << removed.error;
    // (5,8) rises toward +x, so its +y edge, on the pen's north fence line, slopes.
    MapGetSurfaceElementAt(TileCoordsXY{ 5, 8 })->setSlope(kTileSlopeNESideUp);
    const EnclosureMapView map;
    ASSERT_EQ(map.edgeTopZ({ 5, 8 }, kNorth), ground + kLandStep);

    for (const auto object : kFlatOnlyDoors)
        EXPECT_NE(placeWall({ 5, 8 }, kNorth, object).error, GameActions::Status::ok) << object;

    EXPECT_EQ(DetectRegion(map, { 5, 5 }).reason, RegionReason::leak);
    const auto check = CheckAnimalPlacement(map, { 5, 5 });
    EXPECT_FALSE(check.enclosed);
    EXPECT_EQ(check.error, STR_ZOO_AREA_NOT_ENCLOSED);
}

// M25b: each pen fence goes on a sloped edge in all four edge directions, rising either way along the edge (wall slope
// 1 and 2), and the painter draws the frame whose run rises the same way as the ground. The expected frame comes from
// the ground alone: an x-run (edges 1, 3) draws 2 when it is high at x = 0 and 4 when high at x = 32; a y-run (edges 0,
// 2) draws 3 when high at y = 0 and 5 when high at y = 32 (the frame layout the art draws, tools/zoo-art).
namespace
{
    // The four single-corner slopes: each raises one corner, so two of the tile's edges slope, one each way.
    constexpr std::array<uint8_t, 4> kCornerSlopes{ kTileSlopeNCornerUp, kTileSlopeECornerUp, kTileSlopeSCornerUp,
                                                    kTileSlopeWCornerUp };

    // Ground height at the two ends of `edge` of `tile`, a unit in from the edge and its corners: (low-coordinate end,
    // high-coordinate end) along the edge.
    std::pair<int32_t, int32_t> EdgeEndHeights(const TileCoordsXY& tile, Direction edge)
    {
        const auto origin = tile.toCoordsXY();
        const int32_t across = (edge == 0 || edge == 3) ? 1 : kCoordsXYStep - 2;
        const auto at = [&](int32_t along) {
            const bool alongX = edge == 1 || edge == 3;
            return TileElementHeight(origin + (alongX ? CoordsXY{ along, across } : CoordsXY{ across, along }));
        };
        return { at(1), at(kCoordsXYStep - 2) };
    }

    // An edge slopes when its ends are most of a land step apart (the points sit a unit in, so a level edge beside a
    // raised corner can read a unit or two off).
    bool Slopes(std::pair<int32_t, int32_t> ends)
    {
        return std::abs(ends.first - ends.second) >= kLandStep / 2;
    }

    uint32_t ExpectedFrame(Direction edge, std::pair<int32_t, int32_t> ends)
    {
        const bool alongX = edge == 1 || edge == 3;
        if (!Slopes(ends))
            return alongX ? 0 : 1;
        const bool highAtStart = ends.first > ends.second;
        if (alongX)
            return highAtStart ? 2 : 4;
        return highAtStart ? 3 : 5;
    }

    // The image offsets (from the wall's first image) the tile painter draws for walls of `entry` on `tile`. Headless,
    // image indices of other painters can fall in the wall's range, so a call counts only with PaintWallWall's box: one
    // unit thick, 28 or 29 long and `height * 8 - 2` high.
    std::vector<uint32_t> PaintedWallFrames(const TileCoordsXY& tile, const WallSceneryEntry& entry)
    {
        auto session = std::make_unique<PaintSession>();
        session->rt.y = -100000;
        session->rt.height = 200000;
        session->rt.width = 200000;
        session->QuadrantBackIndex = std::numeric_limits<uint32_t>::max();
        PaintCallRecorder recorder;
        session->Recorder = &recorder;
        TileElementPaintSetup(*session, tile.toCoordsXY());
        std::vector<uint32_t> frames;
        for (const auto& call : recorder.calls())
        {
            const uint32_t offset = call.imageIndex - entry.image;
            const auto& box = call.boundLength;
            const bool isWallBox = std::min(box.x, box.y) == 1 && (std::max(box.x, box.y) == 28 || std::max(box.x, box.y) == 29)
                && box.z == entry.height * 8 - 2;
            if (offset < 12 && isWallBox)
                frames.push_back(offset);
        }
        return frames;
    }

    // The encounter hatch also needs a footpath beside its edge (D-3303), a rule about paths, not slopes, which the
    // editor skips; the sweep below places it the editor's way, and AnEncounterHatchStandsOnASlopedPenEdgeBesideAPath
    // places it on a real pen beside a real path.
    class ScopedEditorSceneFor
    {
    public:
        explicit ScopedEditorSceneFor(std::string_view object)
            : _previous(gLegacyScene)
        {
            if (object == kEncounterKioskObject)
                gLegacyScene = LegacyScene::scenarioEditor;
        }
        ~ScopedEditorSceneFor()
        {
            gLegacyScene = _previous;
        }
        ScopedEditorSceneFor(const ScopedEditorSceneFor&) = delete;
        ScopedEditorSceneFor& operator=(const ScopedEditorSceneFor&) = delete;

    private:
        LegacyScene _previous;
    };

    const WallElement* OnlyWall(const TileCoordsXY& tile)
    {
        const WallElement* found = nullptr;
        for (const auto* wall : TileElementsView<WallElement>(tile))
        {
            if (found != nullptr)
                return nullptr;
            found = wall;
        }
        return found;
    }
} // namespace

TEST_F(ZooSlopedPen, EveryPenFenceStandsOnASlopedEdgeInEveryDirectionWithTheMatchingFrame)
{
    for (const auto object : kSlopedFences)
    {
        SCOPED_TRACE(std::string(object));
        buildFlat({ 0, 0 }, { 0, 0 }, false);
        std::array<std::array<bool, 3>, 4> slopesSeen{}; // [edge][wall slope 1 or 2]
        int32_t tileIndex = 0;
        for (Direction edge = 0; edge < 4; edge++)
            for (const auto cornerSlope : kCornerSlopes)
            {
                // One tile per case, two apart so no wall sits beside another.
                const TileCoordsXY tile{ 2 + 2 * (tileIndex % 6), 2 + 2 * (tileIndex / 6) };
                tileIndex++;
                MapGetSurfaceElementAt(tile)->setSlope(cornerSlope);
                const auto ends = EdgeEndHeights(tile, edge);
                if (!Slopes(ends))
                    continue; // this corner leaves the edge level
                const auto label = "edge " + std::to_string(edge) + " slope " + std::to_string(cornerSlope);

                {
                    const ScopedEditorSceneFor scene(object);
                    ASSERT_EQ(placeWall(tile, edge, object).error, GameActions::Status::ok) << label;
                }
                const auto* wall = OnlyWall(tile);
                ASSERT_NE(wall, nullptr) << label;
                ASSERT_TRUE(wall->getSlope() == 1 || wall->getSlope() == 2) << label;
                slopesSeen[edge][wall->getSlope()] = true;
                EXPECT_EQ(wall->getBaseZ(), MapGetSurfaceElementAt(tile)->getBaseZ()) << label << ": not on the low end";

                const auto* entry = wall->getEntry();
                ASSERT_NE(entry, nullptr) << label;
                const auto frame = ExpectedFrame(edge, ends);
                auto expected = std::vector<uint32_t>{ frame };
                if (entry->flags.has(WallSceneryFlag::hasGlass))
                    expected.push_back(frame + 6); // the pane over the frame
                EXPECT_EQ(PaintedWallFrames(tile, *entry), expected) << label;
            }
        for (Direction edge = 0; edge < 4; edge++)
            EXPECT_TRUE(slopesSeen[edge][1] && slopesSeen[edge][2]) << "edge " << edge << " missed a slope direction";
    }
}

// M25b: a pen fenced with any pen fence across a ramp (its north and south lines run up the slope) is one enclosure.
namespace
{
    using Layout::ApplyRegion;
    using Layout::HeightGrid;
    using Layout::SettleSlopes;
    using Layout::TileRect;
} // namespace

TEST_F(ZooSlopedPen, APenFencedAcrossARampIsOneEnclosure)
{
    constexpr int32_t kSide = 16;
    constexpr TileRect kRampPen{ 5, 5, 9, 9 };
    const auto grid = SettleSlopes(ApplyRegion(
        ApplyRegion(HeightGrid::Flat(kSide, kSide, 14), { { 7, 1, 14, 14 }, false, 16 }), { { 8, 1, 14, 14 }, false, 18 }));
    for (const auto object : kSlopedFences)
    {
        SCOPED_TRACE(std::string(object));
        const auto built = ScriptedParkBuilder(gameState(), *context)
                               .map(kSide, kSide)
                               .terrain(grid)
                               .ownAll()
                               .fenceRect({ kRampPen.x0, kRampPen.y0 }, { kRampPen.x1, kRampPen.y1 }, object)
                               .finish();
        ASSERT_TRUE(built.success) << built.error;
        ASSERT_NE(MapGetSurfaceElementAt(TileCoordsXY{ 7, 5 })->getSlope(), kTileSlopeFlat) << "the fence line slopes";
        const EnclosureMapView map;
        const auto region = DetectRegion(map, { 7, 7 });
        ASSERT_TRUE(region.enclosed);
        EXPECT_EQ(region.tiles.size(), 5u * 5u);
    }
}

TEST_F(ZooSlopedPen, EveryZooFenceHoldsOnARidge)
{
    for (const auto object : { kWoodFenceObject, kSteelFenceObject, kGateObject })
    {
        SCOPED_TRACE(std::string(object));
        buildFlat({ 3, 4 }, { 8, 6 });
        // Ridge between x = 5 and x = 6: (5,y) rises toward +x, (6,y) toward -x. The ridge edge is level.
        for (int32_t y = 4; y <= 6; y++)
        {
            MapGetSurfaceElementAt(TileCoordsXY{ 5, y })->setSlope(kTileSlopeNESideUp);
            MapGetSurfaceElementAt(TileCoordsXY{ 6, y })->setSlope(kTileSlopeSWSideUp);
        }
        for (int32_t y = 4; y <= 6; y++)
            ASSERT_EQ(placeWall({ 5, y }, kEast, object).error, GameActions::Status::ok) << "y " << y;

        const EnclosureMapView map;
        const auto west = DetectRegion(map, { 4, 5 });
        ASSERT_TRUE(west.enclosed);
        EXPECT_EQ(west.tiles.size(), 9u); // x 3..5: the far side of the ridge stays out
        const auto east = DetectRegion(map, { 7, 5 });
        ASSERT_TRUE(east.enclosed);
        EXPECT_EQ(east.tiles.size(), 9u);
    }
}

// M25b: the encounter hatch on a sloped pen edge, as a player builds it: a pen across a ramp, a path running up the ramp
// outside its north fence line, and the hatch put in place of one sloped fence panel beside the path. It stands at the
// low end, draws its sloped frame and the pen stays closed.
TEST_F(ZooSlopedPen, AnEncounterHatchStandsOnASlopedPenEdgeBesideAPath)
{
    constexpr int32_t kSide = 16;
    const auto grid = SettleSlopes(ApplyRegion(
        ApplyRegion(HeightGrid::Flat(kSide, kSide, 14), { { 7, 1, 14, 14 }, false, 16 }), { { 8, 1, 14, 14 }, false, 18 }));
    const auto built = ScriptedParkBuilder(gameState(), *context)
                           .map(kSide, kSide)
                           .terrain(grid)
                           .ownAll()
                           .fenceRect({ 5, 5 }, { 9, 9 }, kSteelFenceObject)
                           .pathLine({ 4, 10 }, { 10, 10 })
                           .removeFence({ 6, 9 }, kNorth)
                           .finish();
    ASSERT_TRUE(built.success) << built.error;
    gameState().cheats.ignoreResearchStatus = true;
    const TileCoordsXY tile{ 6, 9 };
    const auto ends = EdgeEndHeights(tile, kNorth);
    ASSERT_TRUE(Slopes(ends)) << "the hatch's edge runs up the ramp";

    ASSERT_EQ(placeWall(tile, kNorth, kEncounterKioskObject).error, GameActions::Status::ok);
    const auto* wall = OnlyWall(tile);
    ASSERT_NE(wall, nullptr);
    EXPECT_TRUE(wall->getSlope() == 1 || wall->getSlope() == 2);
    EXPECT_EQ(wall->getBaseZ(), MapGetSurfaceElementAt(tile)->getBaseZ());
    EXPECT_EQ(PaintedWallFrames(tile, *wall->getEntry()), std::vector<uint32_t>{ ExpectedFrame(kNorth, ends) });

    const EnclosureMapView map;
    const auto region = DetectRegion(map, { 7, 7 });
    ASSERT_TRUE(region.enclosed);
    EXPECT_EQ(region.tiles.size(), 5u * 5u);
}

// Writes the park of the M25b capture when ZOO_SLOPED_FENCE_CAPTURE names a .park file: every pen fence fences two pens,
// one straddling a ridge that runs along y (its x-run edges, directions 1 and 3, rise and fall) and one straddling a ridge
// along x (directions 0 and 2). Fence k's pens are at x 4..6 / y 4+5k..5+5k (ridge column x 5) and at x 12+5k..13+5k /
// y 4..6 (ridge row y 5). The hatch goes in the editor's way (ScopedEditorSceneFor). Skipped otherwise. The stills are
// RCT2-mode captures, never committed.
TEST_F(ZooSlopedPen, WritesTheSlopedFenceCapture)
{
    const char* path = std::getenv("ZOO_SLOPED_FENCE_CAPTURE");
    if (path == nullptr)
        GTEST_SKIP() << "set ZOO_SLOPED_FENCE_CAPTURE to write the sloped fence capture park";
    constexpr int32_t kSide = 56;
    constexpr int32_t kStride = 5;
    const int32_t count = static_cast<int32_t>(kSlopedFences.size());
    auto grid = HeightGrid::Flat(kSide, kSide, 14);
    grid = ApplyRegion(grid, { { 5, 2, 5, 4 + kStride * count }, false, 16 });
    grid = ApplyRegion(grid, { { 10, 5, 12 + kStride * count, 5 }, false, 16 });
    const auto built = ScriptedParkBuilder(gameState(), *context).map(kSide, kSide).terrain(SettleSlopes(grid)).ownAll().finish();
    ASSERT_TRUE(built.success) << built.error;
    for (int32_t k = 0; k < count; k++)
    {
        const auto object = kSlopedFences[k];
        const ScopedEditorSceneFor scene(object);
        const auto fenced = ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                                .fenceRect({ 4, 4 + kStride * k }, { 6, 5 + kStride * k }, object)
                                .fenceRect({ 12 + kStride * k, 4 }, { 13 + kStride * k, 6 }, object)
                                .finish();
        ASSERT_TRUE(fenced.success) << object << ": " << fenced.error;
    }
    gameState().entities.removeFloatingEntities(); // the "-£12" build costs over every fence
    OpenRCT2::ParkFileExporter exporter;
    OpenRCT2::FileStream stream(path, OpenRCT2::FileMode::write);
    exporter.Export(gameState(), stream, kParkFileSaveCompressionLevel);
}

// M25 (D-3713): the scripted builder places a fence the way the in-game wall tool does (auto height, z = 0), so a fence
// line on a ridge edge, which the engine lifts one land step, is placed at the height it asks for. (A fence line up a ramp
// is APenFencedAcrossARampIsOneEnclosure, M25b.)
namespace
{
    constexpr int32_t kMapSide = 16;
    constexpr TileRect kPen{ 5, 5, 9, 9 };

    // Flat land at 14 with `edit` applied, settled into slopes, laid by the builder, then the pen fenced.
    template<typename Edit>
    ScriptedParkResult FencedOnTerrain(GameState_t& state, IContext& context, Edit edit)
    {
        const auto grid = SettleSlopes(edit(HeightGrid::Flat(kMapSide, kMapSide, 14)));
        return ScriptedParkBuilder(state, context)
            .map(kMapSide, kMapSide)
            .terrain(grid)
            .ownAll()
            .fenceRect({ kPen.x0, kPen.y0 }, { kPen.x1, kPen.y1 }, kSteelFenceObject)
            .finish();
    }

    void ExpectOnePenOfTheRect(int32_t tiles)
    {
        const EnclosureMapView map;
        const auto region = DetectRegion(map, { 7, 7 });
        ASSERT_TRUE(region.enclosed);
        EXPECT_EQ(region.tiles.size(), static_cast<size_t>(tiles));
    }
}

TEST_F(ZooSlopedPen, ABuilderFenceSitsOnTheRimOfASunkenPen)
{
    // The pen is one land step below the ground all round: every fence edge is a ridge, one step up from the tile.
    const auto built = FencedOnTerrain(gameState(), *context, [](const HeightGrid& flat) {
        return ApplyRegion(ApplyRegion(flat, { { 1, 1, 14, 14 }, false, 16 }), { kPen, false, 14 });
    });
    ASSERT_TRUE(built.success) << built.error;
    ExpectOnePenOfTheRect(5 * 5);
}

TEST_F(ZooSlopedPen, ABuilderFenceHoldsAPenWithAHillInsideAndLevelEdges)
{
    const auto built = FencedOnTerrain(gameState(), *context, [](const HeightGrid& flat) {
        return ApplyRegion(flat, { { 7, 7, 7, 7 }, false, 18 });
    });
    ASSERT_TRUE(built.success) << built.error;
    EXPECT_NE(MapGetSurfaceElementAt(TileCoordsXY{ 6, 7 })->getSlope(), kTileSlopeFlat) << "the hill slopes inside the pen";
    ExpectOnePenOfTheRect(5 * 5);
}

TEST_F(ZooSlopedPen, ARemovedFenceOnARimComesOutAgain)
{
    const auto built = FencedOnTerrain(gameState(), *context, [](const HeightGrid& flat) {
        return ApplyRegion(ApplyRegion(flat, { { 1, 1, 14, 14 }, false, 16 }), { kPen, false, 14 });
    });
    ASSERT_TRUE(built.success) << built.error;
    const auto removed = ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                             .removeFence({ 5, 7 }, 0)
                             .finish();
    ASSERT_TRUE(removed.success) << removed.error;
    const EnclosureMapView map;
    EXPECT_FALSE(DetectRegion(map, { 7, 7 }).enclosed);
}
