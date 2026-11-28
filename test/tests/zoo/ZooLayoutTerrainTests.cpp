/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M25 (D-3701, D-3702): the pure terrain model behind data-driven park layouts. No game state, no context.

#include <gtest/gtest.h>
#include <openrct2/core/Imaging.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/map_generator/HeightMap.hpp>
#include <openrct2/world/map_generator/PngTerrainGenerator.h>
#include <openrct2/world/tile_element/Slope.h>
#include <openrct2/zoo/layout/TerrainGrid.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo::Layout;
using OpenRCT2::World::MapGenerator::HeightMap;

namespace
{
    constexpr int32_t kSize = 14;
    constexpr uint8_t kBase = 14;
    constexpr int32_t kOneStep = 2;
    constexpr int32_t kTwoSteps = 4;

    HeightGrid flat()
    {
        return HeightGrid::Flat(kSize, kSize, kBase);
    }

    HeightGrid raised(const HeightGrid& grid, const TileRect& rect, int32_t by)
    {
        return ApplyRegion(grid, { rect, true, by });
    }

    // World height of one corner of a tile: the engine's own corner lookup over the grid's base height and slope.
    int32_t cornerHeight(const TerrainGrid& terrain, const TileCoordsXY& tile, int32_t direction)
    {
        return MapGetCornerHeight(terrain.height.at(tile), terrain.slopeAt(tile), direction);
    }

    // Corner direction (0 N, 1 E, 2 S, 3 W) -> the lattice point it sits on, from TileElementHeight: N is at the
    // tile's high-x/high-y corner, E at high-x/low-y, S at low-x/low-y, W at low-x/high-y.
    TileCoordsXY latticePoint(const TileCoordsXY& tile, int32_t direction)
    {
        constexpr int32_t kDx[4] = { 1, 1, 0, 0 };
        constexpr int32_t kDy[4] = { 1, 0, 0, 1 };
        return { tile.x + kDx[direction], tile.y + kDy[direction] };
    }

    Image greyImage(uint32_t width, uint32_t height, const std::vector<uint8_t>& values)
    {
        Image image;
        image.Width = width;
        image.Height = height;
        image.Depth = 32;
        image.Stride = width * 4;
        image.Pixels.resize(static_cast<size_t>(image.Stride) * height);
        for (uint32_t y = 0; y < height; y++)
        {
            for (uint32_t x = 0; x < width; x++)
            {
                const auto offset = static_cast<size_t>(y) * image.Stride + static_cast<size_t>(x) * 4;
                const uint8_t v = values[y * width + x];
                image.Pixels[offset] = v;
                image.Pixels[offset + 1] = v;
                image.Pixels[offset + 2] = v;
                image.Pixels[offset + 3] = 255;
            }
        }
        return image;
    }
} // namespace

TEST(ZooLayoutTerrain, APlateauGetsARingOfOneStepSlopes)
{
    const TileRect plateau{ 4, 4, 7, 7 };
    const auto terrain = SettleSlopes(raised(flat(), plateau, kOneStep));

    for (int32_t y = 1; y < kSize - 1; y++)
    {
        for (int32_t x = 1; x < kSize - 1; x++)
        {
            const bool isPlateau = x >= plateau.x0 && x <= plateau.x1 && y >= plateau.y0 && y <= plateau.y1;
            const bool isRing = !isPlateau && x >= plateau.x0 - 1 && x <= plateau.x1 + 1 && y >= plateau.y0 - 1
                && y <= plateau.y1 + 1;
            const TileCoordsXY tile{ x, y };
            EXPECT_EQ(terrain.height.at(tile), isPlateau ? kBase + kOneStep : kBase) << x << "," << y;
            EXPECT_EQ(terrain.slopeAt(tile) != kTileSlopeFlat, isRing) << x << "," << y;
        }
    }
    // Each side of the ring rises toward the plateau, and each outer corner raises the one corner that touches it.
    EXPECT_EQ(terrain.slopeAt({ 3, 5 }), kTileSlopeNESideUp);
    EXPECT_EQ(terrain.slopeAt({ 8, 5 }), kTileSlopeSWSideUp);
    EXPECT_EQ(terrain.slopeAt({ 5, 3 }), kTileSlopeNWSideUp);
    EXPECT_EQ(terrain.slopeAt({ 5, 8 }), kTileSlopeSESideUp);
    EXPECT_EQ(terrain.slopeAt({ 3, 3 }), kTileSlopeNCornerUp);
    EXPECT_EQ(terrain.slopeAt({ 8, 8 }), kTileSlopeSCornerUp);
    EXPECT_EQ(terrain.slopeAt({ 8, 3 }), kTileSlopeWCornerUp);
    EXPECT_EQ(terrain.slopeAt({ 3, 8 }), kTileSlopeECornerUp);
}

TEST(ZooLayoutTerrain, SharedCornersMeetExceptAcrossCliffs)
{
    auto grid = raised(flat(), { 3, 3, 6, 6 }, kOneStep);
    grid = raised(grid, { 7, 7, 10, 10 }, kTwoSteps);
    ASSERT_EQ(grid.at({ 4, 4 }), kBase + kOneStep);
    ASSERT_EQ(grid.at({ 8, 8 }), kBase + kTwoSteps);
    const auto terrain = SettleSlopes(grid);

    // At every lattice point, the tiles within one step of the highest tile there see the same ground height. A tile two
    // or more steps lower is across a cliff, which the engine draws as a wall.
    struct Meeting
    {
        int32_t baseHeight;
        int32_t corner;
        TileCoordsXY tile;
    };
    std::map<std::pair<int32_t, int32_t>, std::vector<Meeting>> meetings;
    for (int32_t y = 1; y < kSize - 1; y++)
    {
        for (int32_t x = 1; x < kSize - 1; x++)
        {
            const TileCoordsXY tile{ x, y };
            for (int32_t d = 0; d < 4; d++)
            {
                const auto point = latticePoint(tile, d);
                meetings[{ point.x, point.y }].push_back({ terrain.height.at(tile), cornerHeight(terrain, tile, d), tile });
            }
        }
    }
    for (const auto& [point, atPoint] : meetings)
    {
        int32_t highest = 0;
        for (const auto& m : atPoint)
            highest = std::max(highest, m.baseHeight);
        std::optional<int32_t> shared;
        for (const auto& m : atPoint)
        {
            if (highest - m.baseHeight >= kTwoSteps)
                continue;
            if (!shared)
                shared = m.corner;
            EXPECT_EQ(m.corner, *shared) << "tile " << m.tile.x << "," << m.tile.y << " at point " << point.first << ","
                                         << point.second;
        }
    }
}

TEST(ZooLayoutTerrain, APitTileIsFilledFlat)
{
    // A one-tile pit, one step and then three steps deep: no corner of it can slope down, so it fills to its neighbours.
    for (const int32_t depth : { kOneStep, 3 * kTwoSteps })
    {
        const auto pitted = ApplyRegion(flat(), { { 6, 6, 6, 6 }, true, -depth });
        ASSERT_EQ(pitted.at({ 6, 6 }), kBase - depth);
        const auto terrain = SettleSlopes(pitted);
        for (int32_t y = 1; y < kSize - 1; y++)
        {
            for (int32_t x = 1; x < kSize - 1; x++)
            {
                EXPECT_EQ(terrain.height.at({ x, y }), kBase) << "depth " << depth << " at " << x << "," << y;
                EXPECT_EQ(terrain.slopeAt({ x, y }), kTileSlopeFlat) << "depth " << depth << " at " << x << "," << y;
            }
        }
    }
}

TEST(ZooLayoutTerrain, ACliffKeepsItsLowSideOneStepSloped)
{
    const auto terrain = SettleSlopes(raised(flat(), { 4, 4, 7, 7 }, kTwoSteps));

    // The plateau stays two steps up and flat, the low ground stays where it is, and the low side of the cliff leans
    // up one step toward it.
    EXPECT_EQ(terrain.height.at({ 5, 5 }), kBase + kTwoSteps);
    EXPECT_EQ(terrain.slopeAt({ 5, 5 }), kTileSlopeFlat);
    EXPECT_EQ(terrain.height.at({ 3, 5 }), kBase);
    EXPECT_EQ(terrain.slopeAt({ 3, 5 }), kTileSlopeNESideUp);
    EXPECT_EQ(terrain.height.at({ 2, 5 }), kBase);
    EXPECT_EQ(terrain.slopeAt({ 2, 5 }), kTileSlopeFlat);
}

TEST(ZooLayoutTerrain, AnInnerCliffCornerGetsTheDiagonalSlope)
{
    // An L-shaped plateau two steps up leaves an inner corner at (4,4): three of its corners rise, and the tile across
    // the missing corner is two steps up, so the engine slopes it up two steps on the far corner.
    auto grid = raised(flat(), { 5, 3, 8, 8 }, kTwoSteps);
    grid = raised(grid, { 3, 5, 8, 8 }, kTwoSteps);
    const auto terrain = SettleSlopes(grid);

    EXPECT_EQ(terrain.slopeAt({ 4, 4 }), kTileSlopeSCornerDown | kTileSlopeDiagonalFlag);
}

TEST(ZooLayoutTerrain, GreyscaleMapsLowToHighInEvenSteps)
{
    for (const auto& [low, high] : { std::pair{ 14, 26 }, std::pair{ 2, 254 } })
    {
        EXPECT_EQ(HeightFromGreyscale(0, low, high), low);
        EXPECT_EQ(HeightFromGreyscale(255, low, high), high);
        int32_t previous = low;
        for (int32_t v = 0; v <= 255; v++)
        {
            const int32_t h = HeightFromGreyscale(static_cast<uint8_t>(v), low, high);
            EXPECT_EQ(h % 2, 0) << "v=" << v;
            EXPECT_GE(h, previous) << "v=" << v << " range " << low << ".." << high;
            previous = h;
        }
    }
    EXPECT_THROW(HeightFromGreyscale(0, 15, 26), std::invalid_argument);
    EXPECT_THROW(HeightFromGreyscale(0, 26, 14), std::invalid_argument);
}

TEST(ZooLayoutTerrain, ImageOrientationMatchesTheMapGenerator)
{
    // 4 wide, 2 high, every pixel distinct. The generator puts pixel (x, y) on tile (y + 1, x + 1).
    const std::vector<uint8_t> values = { 0, 32, 64, 96, 128, 160, 192, 255 };
    const auto map = World::MapGenerator::HeightMapFromImage(greyImage(4, 2, values));
    ASSERT_EQ(map.width, 4);
    ASSERT_EQ(map.height, 2);
    for (int32_t y = 0; y < 2; y++)
    {
        for (int32_t x = 0; x < 4; x++)
        {
            EXPECT_EQ((map[{ x, y }]), values[static_cast<size_t>(y) * 4 + static_cast<size_t>(x)]);
        }
    }

    constexpr int32_t kLow = 2;
    constexpr int32_t kHigh = 254;
    const auto atDefaultOrigin = HeightsFromImage(flat(), map, { 1, 1 }, kLow, kHigh);
    const auto shifted = HeightsFromImage(flat(), map, { 3, 5 }, kLow, kHigh);
    for (int32_t y = 0; y < 2; y++)
    {
        for (int32_t x = 0; x < 4; x++)
        {
            const auto expected = HeightFromGreyscale(values[static_cast<size_t>(y) * 4 + static_cast<size_t>(x)], kLow, kHigh);
            EXPECT_EQ(World::MapGenerator::HeightmapCoordToTileCoordsXY(x, y), TileCoordsXY(y + 1, x + 1));
            EXPECT_EQ(atDefaultOrigin.at({ y + 1, x + 1 }), expected) << "pixel " << x << "," << y;
            EXPECT_EQ(shifted.at({ y + 3, x + 5 }), expected) << "pixel " << x << "," << y << " at origin 3,5";
        }
    }
    // Tiles the image does not cover keep their height.
    EXPECT_EQ(atDefaultOrigin.at({ 6, 6 }), kBase);
}

// M26 (D-3743): a moat is cut after settling. A one-tile pit fills back to its neighbours when it is settled with them, so
// the trench has to be a constraint laid over the settled ground.
TEST(ZooLayoutTerrain, ADryMoatKeepsItsDepthAfterSettle)
{
    const auto settled = SettleSlopes(raised(flat(), { 8, 4, 10, 9 }, kOneStep));

    const auto cut = CutTrenches(settled, { { { 6, 6, 6, 8 }, 2 * kTwoSteps, std::nullopt } });

    for (int32_t y = 6; y <= 8; y++)
    {
        EXPECT_EQ(cut.height.at({ 6, y }), kBase - 2 * kTwoSteps) << "row " << y;
        EXPECT_EQ(cut.slopeAt({ 6, y }), kTileSlopeFlat) << "row " << y;
    }
    // Everything else is the settled terrain, slopes included.
    for (int32_t y = 0; y < kSize; y++)
        for (int32_t x = 0; x < kSize; x++)
            if (x != 6 || y < 6 || y > 8)
            {
                EXPECT_EQ(cut.height.at({ x, y }), settled.height.at({ x, y })) << x << "," << y;
                EXPECT_EQ(cut.slopeAt({ x, y }), settled.slopeAt({ x, y })) << x << "," << y;
            }
}

TEST(ZooLayoutTerrain, AWaterMoatCountsItsDepthFromTheWaterSurface)
{
    const auto settled = SettleSlopes(flat());

    const auto cut = CutTrenches(settled, { { { 6, 6, 7, 6 }, kTwoSteps, kBase - kOneStep } });

    EXPECT_EQ(cut.height.at({ 6, 6 }), kBase - kOneStep - kTwoSteps);
    EXPECT_EQ(cut.height.at({ 7, 6 }), kBase - kOneStep - kTwoSteps);
    EXPECT_EQ(cut.height.at({ 8, 6 }), kBase);
}
