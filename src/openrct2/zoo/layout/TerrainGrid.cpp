/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "TerrainGrid.h"

#include "../../world/MapLimits.h"
#include "../../world/map_generator/HeightMap.hpp"
#include "../../world/map_generator/PngTerrainGenerator.h"
#include "../../world/tile_element/Slope.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

namespace OpenRCT2::Zoo::Layout
{
    namespace
    {
        constexpr int32_t kStep = 2;
        constexpr int32_t kDiagonalDrop = 2 * kStep;
        constexpr int32_t kGreyscaleMax = 255;

        // The slope flag for each tile corner and the corner's local position (1 = the high-coordinate side). From
        // TileElementHeight: the N corner is at (1,1), E at (1,0), S at (0,0), W at (0,1).
        struct Corner
        {
            uint8_t flag;
            int32_t cornerX;
            int32_t cornerY;
            uint8_t downFlags; // the slope when only this corner is not raised
        };

        constexpr std::array<Corner, 4> kCorners = { {
            { kTileSlopeNCornerUp, 1, 1, kTileSlopeNCornerDown },
            { kTileSlopeECornerUp, 1, 0, kTileSlopeECornerDown },
            { kTileSlopeSCornerUp, 0, 0, kTileSlopeSCornerDown },
            { kTileSlopeWCornerUp, 0, 1, kTileSlopeWCornerDown },
        } };

        constexpr int32_t cornerStep(int32_t local)
        {
            return local != 0 ? 1 : -1;
        }

        int32_t heightAt(const HeightGrid& grid, const TileCoordsXY& tile)
        {
            return grid.at(tile);
        }

        // The kTileSlope* bits for one interior tile, from the heights around it.
        uint8_t slopeOf(const HeightGrid& grid, const TileCoordsXY& tile)
        {
            const int32_t own = heightAt(grid, tile);
            uint8_t slope = kTileSlopeFlat;
            for (const auto& corner : kCorners)
            {
                const int32_t dx = cornerStep(corner.cornerX);
                const int32_t dy = cornerStep(corner.cornerY);
                const bool isRaised = heightAt(grid, { tile.x + dx, tile.y }) > own
                    || heightAt(grid, { tile.x, tile.y + dy }) > own || heightAt(grid, { tile.x + dx, tile.y + dy }) > own;
                if (isRaised)
                    slope |= corner.flag;
            }
            if (slope == kTileSlopeRaisedCornersMask)
                return slope;

            // One corner down, and the tile diagonally across from the corner opposite it is two or more steps up: the
            // opposite corner rises two steps (the engine's diagonal slope).
            for (const auto& corner : kCorners)
            {
                if (slope != corner.downFlags)
                    continue;
                const int32_t dx = -cornerStep(corner.cornerX);
                const int32_t dy = -cornerStep(corner.cornerY);
                if (heightAt(grid, { tile.x + dx, tile.y + dy }) - own >= kDiagonalDrop)
                    slope |= kTileSlopeDiagonalFlag;
            }
            return slope;
        }

        uint8_t clampEven(int32_t value)
        {
            const int32_t clamped = std::clamp<int32_t>(value, kMinimumLandHeight, kMaximumLandHeight);
            return static_cast<uint8_t>(clamped & ~1);
        }

        constexpr int32_t kShoreBedDepth = 2; // wet tiles are dug one step below the water surface

        bool isInterior(const HeightGrid& grid, const TileCoordsXY& tile)
        {
            return tile.x >= 1 && tile.y >= 1 && tile.x <= grid.width - 2 && tile.y <= grid.height - 2;
        }

        size_t indexOf(const HeightGrid& grid, const TileCoordsXY& tile)
        {
            return static_cast<size_t>(tile.y) * static_cast<size_t>(grid.width) + static_cast<size_t>(tile.x);
        }

        // The interior tiles next to any of `ring` (all eight neighbours) that are not in `seen`; marks them seen.
        std::vector<TileCoordsXY> NextRing(const HeightGrid& grid, const std::vector<TileCoordsXY>& ring, std::vector<bool>& seen)
        {
            std::vector<TileCoordsXY> next;
            for (const auto& tile : ring)
            {
                for (int32_t dy = -1; dy <= 1; dy++)
                {
                    for (int32_t dx = -1; dx <= 1; dx++)
                    {
                        const TileCoordsXY neighbour{ tile.x + dx, tile.y + dy };
                        if (!isInterior(grid, neighbour) || seen[indexOf(grid, neighbour)])
                            continue;
                        seen[indexOf(grid, neighbour)] = true;
                        next.push_back(neighbour);
                    }
                }
            }
            return next;
        }
    } // namespace

    HeightGrid HeightGrid::Flat(int32_t width, int32_t height, uint8_t landHeight)
    {
        return { width, height, std::vector<uint8_t>(static_cast<size_t>(width) * static_cast<size_t>(height), landHeight) };
    }

    bool HeightGrid::contains(const TileCoordsXY& tile) const
    {
        return tile.x >= 0 && tile.y >= 0 && tile.x < width && tile.y < height;
    }

    uint8_t HeightGrid::at(const TileCoordsXY& tile) const
    {
        return cells.at(static_cast<size_t>(tile.y) * static_cast<size_t>(width) + static_cast<size_t>(tile.x));
    }

    HeightGrid ApplyRegion(const HeightGrid& grid, const RegionEdit& edit)
    {
        HeightGrid result = grid;
        const int32_t xLow = std::max(edit.rect.x0, 0);
        const int32_t yLow = std::max(edit.rect.y0, 0);
        const int32_t xHigh = std::min(edit.rect.x1, grid.width - 1);
        const int32_t yHigh = std::min(edit.rect.y1, grid.height - 1);
        for (int32_t y = yLow; y <= yHigh; y++)
        {
            for (int32_t x = xLow; x <= xHigh; x++)
            {
                const auto index = static_cast<size_t>(y) * static_cast<size_t>(grid.width) + static_cast<size_t>(x);
                const int32_t target = edit.isRelative ? grid.cells[index] + edit.value : edit.value;
                result.cells[index] = clampEven(target);
            }
        }
        return result;
    }

    uint8_t HeightFromGreyscale(uint8_t value, int32_t low, int32_t high)
    {
        if (low > high || (low & 1) != 0 || (high & 1) != 0)
            throw std::invalid_argument("greyscale heights need even low <= high");
        const int32_t mapped = low + (static_cast<int32_t>(value) * (high - low)) / kGreyscaleMax;
        return clampEven(mapped);
    }

    HeightGrid HeightsFromImage(
        const HeightGrid& grid, const World::MapGenerator::HeightMap& image, const TileCoordsXY& origin, int32_t low,
        int32_t high)
    {
        HeightGrid result = grid;
        // The generator's tile for pixel (x, y) is (y + 1, x + 1); a different origin shifts that placement.
        const TileCoordsXY shift{ origin.x - 1, origin.y - 1 };
        for (int32_t y = 0; y < image.height; y++)
        {
            for (int32_t x = 0; x < image.width; x++)
            {
                const TileCoordsXY tile = World::MapGenerator::HeightmapCoordToTileCoordsXY(x, y) + shift;
                if (!grid.contains(tile))
                    continue;
                const auto index = static_cast<size_t>(tile.y) * static_cast<size_t>(grid.width) + static_cast<size_t>(tile.x);
                result.cells[index] = HeightFromGreyscale(image[{ x, y }], low, high);
            }
        }
        return result;
    }

    uint8_t TerrainGrid::slopeAt(const TileCoordsXY& tile) const
    {
        return slope.at(static_cast<size_t>(tile.y) * static_cast<size_t>(height.width) + static_cast<size_t>(tile.x));
    }

    TerrainGrid SettleSlopes(const HeightGrid& grid)
    {
        HeightGrid settled = grid;
        std::vector<uint8_t> slope(settled.cells.size(), kTileSlopeFlat);

        // Every pass reads one snapshot, so the result does not depend on tile order. A raised tile never exceeds the
        // highest tile around it, so the heights stay in range and the loop ends.
        for (bool isChanged = true; isChanged;)
        {
            isChanged = false;
            HeightGrid next = settled;
            for (int32_t y = 1; y < settled.height - 1; y++)
            {
                for (int32_t x = 1; x < settled.width - 1; x++)
                {
                    const TileCoordsXY tile{ x, y };
                    const auto index = static_cast<size_t>(y) * static_cast<size_t>(settled.width) + static_cast<size_t>(x);
                    const uint8_t tileSlope = slopeOf(settled, tile);
                    if (tileSlope == kTileSlopeRaisedCornersMask)
                    {
                        next.cells[index] = static_cast<uint8_t>(settled.cells[index] + kStep);
                        isChanged = true;
                    }
                    slope[index] = tileSlope;
                }
            }
            settled = std::move(next);
        }
        return { std::move(settled), std::move(slope) };
    }

    TerrainGrid CutTrenches(const TerrainGrid& settled, const std::vector<TrenchCut>& cuts)
    {
        TerrainGrid result = settled;
        for (const auto& cut : cuts)
        {
            for (int32_t y = std::max(cut.rect.y0, 1); y <= std::min(cut.rect.y1, settled.height.height - 2); y++)
            {
                for (int32_t x = std::max(cut.rect.x0, 1); x <= std::min(cut.rect.x1, settled.height.width - 2); x++)
                {
                    const auto index = static_cast<size_t>(y) * static_cast<size_t>(settled.height.width) + static_cast<size_t>(x);
                    const int32_t reference = cut.from.value_or(settled.height.cells[index]);
                    result.height.cells[index] = clampEven(reference - cut.depth);
                    result.slope[index] = kTileSlopeFlat;
                }
            }
        }
        return result;
    }

    HeightGrid ShoreRings(const HeightGrid& grid, const std::vector<TileCoordsXY>& wetTiles, int32_t level)
    {
        HeightGrid result = grid;
        std::vector<bool> seen(grid.cells.size(), false);
        std::vector<TileCoordsXY> ring;
        for (const auto& tile : wetTiles)
        {
            if (!isInterior(grid, tile) || seen[indexOf(grid, tile)])
                continue;
            seen[indexOf(grid, tile)] = true;
            result.cells[indexOf(grid, tile)] = clampEven(level - kShoreBedDepth);
            ring.push_back(tile);
        }
        for (int32_t k = 1;; k++)
        {
            ring = NextRing(grid, ring, seen);
            const auto limit = clampEven(level + kStep * (k - 1));
            bool isBinding = false;
            for (const auto& tile : ring)
            {
                auto& cell = result.cells[indexOf(grid, tile)];
                if (cell > limit)
                {
                    cell = limit;
                    isBinding = true;
                }
            }
            if (!isBinding)
                return result;
        }
    }

    TerrainGrid PinWetTiles(const TerrainGrid& settled, const std::vector<TileCoordsXY>& wetTiles, int32_t level)
    {
        const auto bed = clampEven(level - kShoreBedDepth);
        TerrainGrid result = settled;
        bool isChanged = false;
        std::vector<TileCoordsXY> pinned;
        for (const auto& tile : wetTiles)
        {
            if (!isInterior(settled.height, tile) || settled.height.at(tile) <= bed)
                continue;
            result.height.cells[indexOf(settled.height, tile)] = bed;
            pinned.push_back(tile);
            isChanged = true;
        }
        if (!isChanged)
            return result;
        // Re-derive every interior slope from the final heights (no lifting this time), then lay the pinned tiles flat.
        for (int32_t y = 1; y < settled.height.height - 1; y++)
            for (int32_t x = 1; x < settled.height.width - 1; x++)
                result.slope[indexOf(settled.height, { x, y })] = slopeOf(result.height, { x, y });
        for (const auto& tile : pinned)
            result.slope[indexOf(settled.height, tile)] = kTileSlopeFlat;
        return result;
    }
} // namespace OpenRCT2::Zoo::Layout
