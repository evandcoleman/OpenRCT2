/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTestFixture.h"

#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/world/Park.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/care/Care.h>
#include <openrct2/zoo/care/WaterSupply.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/layout/TerrainGrid.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/world/Footpath.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/world/tile_element/Slope.h>
#include <map>
#include <optional>
#include "ZooParkChunks.h"
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <algorithm>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;
using OpenRCT2::Zoo::ScriptedParkBuilder;

using ZooScriptedPark = ZooTestFixture;

TEST_F(ZooScriptedPark, BuildsOpenParkWithPathLoop)
{
    // Spawn path (1..2,16) -> entrance (3,16, facing +x into the park) -> stub (4..7,16) -> 9x9 loop (8..16, 12..20).
    auto result = ScriptedParkBuilder(gameState(), *context)
                      .map(32, 32)
                      .flatLand(14)
                      .ownAll()
                      .unown({ 1, 16 }, { 2, 16 })
                      .parkEntrance({ 3, 16 }, 2)
                      .pathLine({ 1, 16 }, { 2, 16 })
                      .peepSpawn({ 1, 16 }, 0)
                      .pathLine({ 4, 16 }, { 8, 16 })
                      .pathLine({ 8, 12 }, { 16, 12 })
                      .pathLine({ 16, 12 }, { 16, 20 })
                      .pathLine({ 16, 20 }, { 8, 20 })
                      .pathLine({ 8, 20 }, { 8, 12 })
                      .entranceFee(0)
                      .openPark()
                      .finish();
    ASSERT_TRUE(result.success) << result.error;

    constexpr size_t kOutsidePath = 2;
    constexpr size_t kStub = 4;
    constexpr size_t kLoopPerimeter = 4 * 8;
    EXPECT_EQ(gameState().mapSize, TileCoordsXY(32, 32));
    EXPECT_EQ(countPathTiles(), kOutsidePath + kStub + kLoopPerimeter);
    EXPECT_TRUE(Park::IsOpen(gameState().park));
    EXPECT_EQ(gLegacyScene, LegacyScene::playing);

    seed();
    tickDays(2);
    EXPECT_GT(gameState().park.numGuestsInPark, 0u);
}

TEST_F(ZooScriptedPark, ReportsFirstFailingAction)
{
    // A path off the map edge must fail the build with a message, not crash.
    auto result = ScriptedParkBuilder(gameState(), *context).map(16, 16).pathLine({ 0, 4 }, { 3, 4 }).finish();
    EXPECT_FALSE(result.success);
    EXPECT_FALSE(result.error.empty());
    EXPECT_EQ(gLegacyScene, LegacyScene::playing);
}

// M12 (D-2209): an inherited zoo's troubles, set up as the editor would leave them.
namespace
{
    constexpr std::string_view kCapybara = "zoo.animal.capybara";
    constexpr std::string_view kTrough = "zoo.scenery_small.water_trough";
    constexpr TileCoordsXY kTroughTile{ 7, 7 };
    constexpr TileCoordsXY kPenTiles[] = { { 5, 5 }, { 6, 5 }, { 5, 6 } };
    constexpr TileCoordsXY kOutside{ 10, 10 };

    // A 4x4 pen (4..7) with a trough and three capybaras, before finish().
    ScriptedParkBuilder& TroubledPen(ScriptedParkBuilder& builder)
    {
        builder.map(16, 16).flatLand(14).ownAll().fenceRect({ 4, 4 }, { 7, 7 }).scenery(kTroughTile, kTrough);
        for (const auto& tile : kPenTiles)
            builder.animal(tile, kCapybara);
        return builder;
    }

    std::vector<Zoo::Animal*> AnimalsById()
    {
        std::vector<Zoo::Animal*> animals;
        for (auto* animal : EntityList<Zoo::Animal>())
            animals.push_back(animal);
        std::sort(animals.begin(), animals.end(), [](const Zoo::Animal* a, const Zoo::Animal* b) {
            return a->id.ToUnderlying() < b->id.ToUnderlying();
        });
        return animals;
    }
} // namespace

TEST_F(ZooScriptedPark, GivesTheFirstAnimalsOfASpeciesACondition)
{
    seed();
    ScriptedParkBuilder builder(gameState(), *context);
    const auto result = TroubledPen(builder)
                            .animalCare(kCapybara, 1, Zoo::AnimalCondition::injured)
                            .animalCare(kCapybara, 1, Zoo::AnimalCondition::ill)
                            .finish();
    ASSERT_TRUE(result.success) << result.error;
    const auto animals = AnimalsById();
    ASSERT_EQ(animals.size(), 3u);
    EXPECT_EQ(animals[0]->condition, Zoo::AnimalCondition::injured);
    EXPECT_EQ(animals[1]->condition, Zoo::AnimalCondition::ill) << "the first without one";
    EXPECT_EQ(animals[2]->condition, Zoo::AnimalCondition::none);
    EXPECT_EQ(animals[1]->conditionDays, 0);

    ScriptedParkBuilder again(gameState(), *context);
    EXPECT_FALSE(TroubledPen(again).animalCare(kCapybara, 4, Zoo::AnimalCondition::ill).finish().success)
        << "only three capybaras";
}

TEST_F(ZooScriptedPark, DriesTheTroughsInARectangle)
{
    seed();
    ScriptedParkBuilder builder(gameState(), *context);
    const auto result = TroubledPen(builder).dryTroughs({ 4, 4 }, { 7, 7 }).openPark().finish();
    ASSERT_TRUE(result.success) << result.error;
    const auto baseZ = MapGetSurfaceElementAt(kTroughTile)->getBaseZ();
    EXPECT_EQ(Zoo::TroughLevelAt(Zoo::GetZooState(gameState()).troughLevels, kTroughTile, baseZ), 0);
    tickDays(1);
    EXPECT_EQ(Zoo::TroughLevelAt(Zoo::GetZooState(gameState()).troughLevels, kTroughTile, baseZ), 0)
        << "still dry once the pens are scanned";
}

TEST_F(ZooScriptedPark, LetsAnAnimalOutWithItsHomeKnown)
{
    seed();
    ScriptedParkBuilder builder(gameState(), *context);
    const auto result = TroubledPen(builder).escapee(kCapybara, kOutside).openPark().finish();
    ASSERT_TRUE(result.success) << result.error;
    tickDays(1);
    const auto animals = AnimalsById();
    ASSERT_EQ(animals.size(), 3u);
    EXPECT_FALSE(animals[2]->isHoused()) << "the newest capybara";
    EXPECT_EQ(animals[2]->homeTile, kPenTiles[2]);
    EXPECT_GT(animals[2]->escapedDays, 0);
    EXPECT_TRUE(animals[0]->isHoused());
}

// M25 (D-3701, D-3703, D-3707): terrain, water and slope-following paths through the builder.
namespace
{
    using namespace OpenRCT2::Zoo::Layout;

    constexpr int32_t kTerrainSize = 16;
    constexpr uint8_t kLowLand = 14;
    constexpr int32_t kLandStep = 2;
    constexpr int32_t kLandHeightToZ = 8;

    HeightGrid FlatGrid()
    {
        return HeightGrid::Flat(kTerrainSize, kTerrainSize, kLowLand);
    }

    HeightGrid Raised(const HeightGrid& grid, const TileRect& rect, int32_t by)
    {
        return ApplyRegion(grid, { rect, true, by });
    }

    // A one-step plateau, a two-step block beside it (a cliff, with an L-shaped inner corner), and a pit.
    HeightGrid HillyGrid()
    {
        auto grid = Raised(FlatGrid(), { 5, 3, 8, 8 }, 2 * kLandStep);
        grid = Raised(grid, { 3, 5, 8, 8 }, 2 * kLandStep);
        grid = Raised(grid, { 10, 10, 13, 13 }, kLandStep);
        return ApplyRegion(grid, { { 11, 4, 11, 4 }, true, -kLandStep });
    }

    // Corner direction (0 N, 1 E, 2 S, 3 W) -> the lattice point it sits on (see TileElementHeight).
    TileCoordsXY LatticePoint(const TileCoordsXY& tile, int32_t direction)
    {
        constexpr int32_t kDx[4] = { 1, 1, 0, 0 };
        constexpr int32_t kDy[4] = { 1, 0, 0, 1 };
        return { tile.x + kDx[direction], tile.y + kDy[direction] };
    }

    std::map<uint32_t, std::vector<uint8_t>> ExportedChunks(GameState_t& gameState)
    {
        MemoryStream stream;
        Zoo::ExportStarterScenario(gameState, stream);
        stream.SetPosition(0);
        auto chunks = ZooTest::ParkChunks(stream);
        chunks.erase(ZooTest::kAuthoringChunkId);
        return chunks;
    }

    // A flat map with a one-step plateau on its east half, for the path and water tests.
    TerrainGrid EastPlateau()
    {
        return SettleSlopes(Raised(FlatGrid(), { 8, 2, 13, 13 }, kLandStep));
    }
} // namespace

TEST_F(ZooScriptedPark, TerrainGridSetsEveryTilesHeightAndSlope)
{
    const auto grid = SettleSlopes(HillyGrid());
    auto result = ScriptedParkBuilder(gameState(), *context).map(kTerrainSize, kTerrainSize).terrain(grid).finish();
    ASSERT_TRUE(result.success) << result.error;

    bool hasCliffSlope = false;
    bool hasDiagonal = false;
    for (int32_t y = 1; y < kTerrainSize - 1; y++)
    {
        for (int32_t x = 1; x < kTerrainSize - 1; x++)
        {
            const TileCoordsXY tile{ x, y };
            const auto* surface = MapGetSurfaceElementAt(tile);
            ASSERT_NE(surface, nullptr);
            EXPECT_EQ(surface->baseHeight, grid.height.at(tile)) << x << "," << y;
            EXPECT_EQ(surface->getSlope(), grid.slopeAt(tile)) << x << "," << y;
            hasCliffSlope |= grid.slopeAt(tile) != kTileSlopeFlat;
            hasDiagonal |= (grid.slopeAt(tile) & kTileSlopeDiagonalFlag) != 0;
        }
    }
    // The fixture really has slopes and a diagonal one, so the loop above checked them.
    EXPECT_TRUE(hasCliffSlope);
    EXPECT_TRUE(hasDiagonal);
}

TEST_F(ZooScriptedPark, NeighbouringTilesMeetAtEveryCorner)
{
    const auto grid = SettleSlopes(HillyGrid());
    auto result = ScriptedParkBuilder(gameState(), *context).map(kTerrainSize, kTerrainSize).terrain(grid).finish();
    ASSERT_TRUE(result.success) << result.error;

    struct Meeting
    {
        int32_t baseHeight;
        int32_t cornerHeight;
        TileCoordsXY tile;
    };
    std::map<std::pair<int32_t, int32_t>, std::vector<Meeting>> meetings;
    bool hasSlopedTile = false;
    for (int32_t y = 1; y < kTerrainSize - 1; y++)
    {
        for (int32_t x = 1; x < kTerrainSize - 1; x++)
        {
            const TileCoordsXY tile{ x, y };
            const auto* surface = MapGetSurfaceElementAt(tile);
            ASSERT_NE(surface, nullptr);
            hasSlopedTile |= surface->getSlope() != kTileSlopeFlat;
            for (int32_t d = 0; d < 4; d++)
            {
                const auto point = LatticePoint(tile, d);
                meetings[{ point.x, point.y }].push_back(
                    { surface->baseHeight, TileElementGetCornerHeight(surface, d), tile });
            }
        }
    }
    ASSERT_TRUE(hasSlopedTile);
    // The tiles within one step of the highest tile at a lattice point see the same ground height there; a tile two or
    // more steps lower is across a cliff.
    for (const auto& [point, atPoint] : meetings)
    {
        int32_t highest = 0;
        for (const auto& m : atPoint)
            highest = std::max(highest, m.baseHeight);
        std::optional<int32_t> shared;
        for (const auto& m : atPoint)
        {
            if (highest - m.baseHeight >= 2 * kLandStep)
                continue;
            if (!shared)
                shared = m.cornerHeight;
            EXPECT_EQ(m.cornerHeight, *shared) << "tile " << m.tile.x << "," << m.tile.y << " at " << point.first << ","
                                               << point.second;
        }
    }
}

TEST_F(ZooScriptedPark, AFlatGridMatchesFlatLand)
{
    // Off the default height, so a terrain() that did nothing would not match.
    constexpr uint8_t kFlatHeight = kLowLand + 2 * kLandStep;
    auto buildFlat = [&](bool useTerrain) {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(kTerrainSize, kTerrainSize);
        if (useTerrain)
            builder.terrain(SettleSlopes(HeightGrid::Flat(kTerrainSize, kTerrainSize, kFlatHeight)));
        else
            builder.flatLand(kFlatHeight);
        auto result = builder.ownAll().finish();
        EXPECT_TRUE(result.success) << result.error;
        return ExportedChunks(gameState());
    };
    const auto viaFlatLand = buildFlat(false);
    const auto viaTerrain = buildFlat(true);

    EXPECT_EQ(viaFlatLand.size(), viaTerrain.size());
    for (const auto& [id, bytes] : viaFlatLand)
        EXPECT_TRUE(viaTerrain.contains(id) && viaTerrain.at(id) == bytes) << "chunk 0x" << std::hex << id << " differs";
}

TEST_F(ZooScriptedPark, WaterFloodsOnlyTilesBelowTheLevel)
{
    // Low ground at 14, a bank at 16 (one step up) and a ridge at 18; the water level is 16.
    constexpr uint8_t kLevel = 16;
    auto heights = Raised(FlatGrid(), { 6, 2, 8, 13 }, kLandStep);
    heights = Raised(heights, { 9, 2, 13, 13 }, 2 * kLandStep);
    const auto grid = SettleSlopes(heights);
    ScriptedParkBuilder builder(gameState(), *context);
    builder.map(kTerrainSize, kTerrainSize).terrain(grid).ownAll();
    for (int32_t y = 1; y < kTerrainSize - 1; y++)
    {
        for (int32_t x = 1; x < kTerrainSize - 1; x++)
            builder.water({ x, y }, kLevel);
    }
    auto result = builder.finish();
    ASSERT_TRUE(result.success) << result.error;

    int32_t floodedTiles = 0;
    for (int32_t y = 1; y < kTerrainSize - 1; y++)
    {
        for (int32_t x = 1; x < kTerrainSize - 1; x++)
        {
            const TileCoordsXY tile{ x, y };
            const auto* surface = MapGetSurfaceElementAt(tile);
            ASSERT_NE(surface, nullptr);
            const bool isBelowLevel = grid.height.at(tile) < kLevel;
            EXPECT_EQ(surface->getWaterHeight(), isBelowLevel ? kLevel * kLandHeightToZ : 0) << x << "," << y;
            floodedTiles += isBelowLevel ? 1 : 0;
        }
    }
    EXPECT_GT(floodedTiles, 0);
    EXPECT_LT(floodedTiles, (kTerrainSize - 2) * (kTerrainSize - 2));
}

TEST_F(ZooScriptedPark, APathUpARampFollowsTheSlope)
{
    // East plateau is one step up: the path along y=5 runs flat, up the ramp tile at x=7, then flat on top.
    const auto grid = EastPlateau();
    ASSERT_EQ(grid.slopeAt({ 7, 5 }), kTileSlopeNESideUp);
    auto result = ScriptedParkBuilder(gameState(), *context)
                      .map(kTerrainSize, kTerrainSize)
                      .terrain(grid)
                      .ownAll()
                      .pathLine({ 3, 5 }, { 11, 5 })
                      .finish();
    ASSERT_TRUE(result.success) << result.error;

    constexpr int32_t kLowZ = kLowLand * kLandHeightToZ;
    constexpr int32_t kHighZ = (kLowLand + kLandStep) * kLandHeightToZ;
    constexpr Direction kUphillIsPlusX = 2;
    for (int32_t x = 3; x <= 11; x++)
    {
        const auto* surface = MapGetSurfaceElementAt(TileCoordsXY{ x, 5 });
        ASSERT_NE(surface, nullptr);
        const auto* path = MapGetPathElementAt(TileCoordsXYZ{ x, 5, surface->baseHeight });
        ASSERT_NE(path, nullptr) << "no path at " << x << ",5";
        const bool isRamp = x == 7;
        EXPECT_EQ(path->isSloped(), isRamp) << x;
        EXPECT_EQ(path->getBaseZ(), x < 8 ? kLowZ : kHighZ) << x;
        if (isRamp)
            EXPECT_EQ(path->getSlopeDirection(), kUphillIsPlusX);
    }
}

TEST_F(ZooScriptedPark, APathOnACornerSlopeIsRefused)
{
    // One tile raised a step: the tile diagonally off it leans up on a single corner, which no path piece fits.
    const auto grid = SettleSlopes(Raised(FlatGrid(), { 5, 5, 5, 5 }, kLandStep));
    ASSERT_EQ(grid.slopeAt({ 4, 4 }), kTileSlopeNCornerUp);
    ScriptedParkBuilder builder(gameState(), *context);
    builder.map(kTerrainSize, kTerrainSize).terrain(grid).ownAll().pathLine({ 4, 2 }, { 4, 4 });
    EXPECT_TRUE(builder.failed());
    const auto result = builder.finish();
    EXPECT_FALSE(result.success);
    EXPECT_NE(result.error.find("4,4"), std::string::npos) << result.error;
    // The run is checked before any of it is laid: nothing is left half built.
    EXPECT_EQ(countPathTiles(), 0u);
}

TEST_F(ZooScriptedPark, APathAcrossARampSidewaysIsRefused)
{
    // The path along x=7 runs up and down the ramp's edge: a sloped piece there would not join its neighbours.
    const auto grid = EastPlateau();
    ScriptedParkBuilder builder(gameState(), *context);
    builder.map(kTerrainSize, kTerrainSize).terrain(grid).ownAll().pathLine({ 7, 4 }, { 7, 6 });
    EXPECT_TRUE(builder.failed());
    EXPECT_EQ(countPathTiles(), 0u);
}
