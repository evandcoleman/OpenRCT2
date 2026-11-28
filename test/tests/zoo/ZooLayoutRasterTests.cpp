/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M29 (D-3774): polygon rasterisation is a pure function of the ring, so these tests need no context.

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/zoo/layout/Raster.h>
#include <set>
#include <utility>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo::Layout;

namespace
{
    constexpr int32_t kSize = 12;

    using Tiles = std::set<std::pair<int32_t, int32_t>>;

    Tiles Raster(const std::vector<TileCoordsXY>& ring)
    {
        Tiles tiles;
        for (const auto& tile : RasterisePolygon(ring, kSize, kSize))
            tiles.emplace(tile.x, tile.y);
        return tiles;
    }

    Tiles Block(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
    {
        Tiles tiles;
        for (int32_t y = y0; y <= y1; y++)
            for (int32_t x = x0; x <= x1; x++)
                tiles.emplace(x, y);
        return tiles;
    }

    Tiles Union(Tiles a, const Tiles& b)
    {
        a.insert(b.begin(), b.end());
        return a;
    }

    Tiles Where(bool (*predicate)(int32_t, int32_t))
    {
        Tiles tiles;
        for (int32_t y = 0; y < kSize; y++)
            for (int32_t x = 0; x < kSize; x++)
                if (predicate(x, y))
                    tiles.emplace(x, y);
        return tiles;
    }

    // A concave L: the 6x3 bar on top plus the 3x3 stem under its west end.
    const std::vector<TileCoordsXY> kLRing{ { 1, 1 }, { 7, 1 }, { 7, 4 }, { 4, 4 }, { 4, 7 }, { 1, 7 } };
} // namespace

TEST(ZooLayoutRaster, ATileIsWetWhenItsCentreIsInside)
{
    // Corners (2,2)..(6,6) wrap tiles 2..5 exactly.
    EXPECT_EQ(Raster({ { 2, 2 }, { 6, 2 }, { 6, 6 }, { 2, 6 } }), Block(2, 2, 5, 5));

    EXPECT_EQ(Raster(kLRing), Union(Block(1, 1, 6, 3), Block(1, 4, 3, 6)));

    // Triangle (0,0)-(6,0)-(0,6): the diagonal x+y=6 passes exactly through the centres of the tiles with x+y=5. The
    // polygon lies west of those centres, so they are outside.
    EXPECT_EQ(Raster({ { 0, 0 }, { 6, 0 }, { 0, 6 } }), Where([](int32_t x, int32_t y) { return x + y <= 4; }));
    // Mirrored: the polygon lies east of the diagonal, so the tiles on it are inside.
    EXPECT_EQ(
        Raster({ { 6, 0 }, { 6, 6 }, { 0, 6 } }), Where([](int32_t x, int32_t y) { return x <= 5 && y <= 5 && x + y >= 5; }));
}

TEST(ZooLayoutRaster, RingOrderAndStartVertexDoNotChangeTheTiles)
{
    const auto expected = Raster(kLRing);
    ASSERT_FALSE(expected.empty());
    auto ring = kLRing;
    for (size_t start = 0; start < ring.size(); start++)
    {
        std::rotate(ring.begin(), ring.begin() + 1, ring.end());
        EXPECT_EQ(Raster(ring), expected) << "start vertex " << start;
        auto reversed = ring;
        std::reverse(reversed.begin(), reversed.end());
        EXPECT_EQ(Raster(reversed), expected) << "reversed, start vertex " << start;
    }
}

TEST(ZooLayoutRaster, TilesOffTheMapAreClippedAndShortRingsCoverNothing)
{
    EXPECT_EQ(Raster({ { 10, 10 }, { 20, 10 }, { 20, 20 }, { 10, 20 } }), Block(10, 10, 11, 11));
    EXPECT_TRUE(Raster({ { 1, 1 }, { 5, 5 } }).empty());
}
