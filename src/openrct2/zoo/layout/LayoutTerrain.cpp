/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../../core/Path.hpp"
#include "../../world/tile_element/Slope.h"
#include "LayoutInternal.h"

#include <algorithm>
#include <exception>
#include <set>

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        // The border cells are never written (the builder works on 1..size-2), but they are neighbours of the tiles next to
        // them. Each takes its interior neighbour's height, so no ring of slopes forms at the map edge.
        HeightGrid MatchBorderToInterior(const HeightGrid& grid)
        {
            HeightGrid result = grid;
            for (int32_t y = 0; y < grid.height; y++)
            {
                for (int32_t x = 0; x < grid.width; x++)
                {
                    const bool isBorder = x == 0 || y == 0 || x == grid.width - 1 || y == grid.height - 1;
                    if (!isBorder)
                        continue;
                    const TileCoordsXY inner{ std::clamp(x, 1, grid.width - 2), std::clamp(y, 1, grid.height - 2) };
                    result.cells[static_cast<size_t>(y) * static_cast<size_t>(grid.width) + static_cast<size_t>(x)] = grid.at(inner);
                }
            }
            return result;
        }

        // Whether every pixel of `image` lands on a usable tile.
        bool FitsInside(const World::MapGenerator::HeightMap& image, const LayoutHeightmap& heightmap, const ParkLayout& layout)
        {
            if (image.width == 0 || image.height == 0)
                return false;
            // Pixel (x, y) is tile (origin.x + y, origin.y + x).
            const auto lastX = heightmap.origin.x + image.height - 1;
            const auto lastY = heightmap.origin.y + image.width - 1;
            return heightmap.origin.x >= 1 && heightmap.origin.y >= 1 && lastX <= layout.width - 2 && lastY <= layout.height - 2;
        }
    } // namespace

    void ResolveLayoutTerrain(ParkLayout& layout, const HeightmapReader& readHeightmap, const std::string& layoutDir, ErrorSink& errors)
    {
        auto grid = HeightGrid::Flat(layout.width, layout.height, static_cast<uint8_t>(layout.terrain.baseHeight));
        if (const auto& heightmap = layout.terrain.heightmap)
        {
            const auto fail = [&errors](const char* path, const std::string& message) { errors.add(path, message); };
            try
            {
                const auto image = readHeightmap(Path::Combine(layoutDir, heightmap->png));
                if (!FitsInside(image, *heightmap, layout))
                    fail(
                        "$.terrain.heightmap",
                        "the " + std::to_string(image.width) + "x" + std::to_string(image.height)
                            + " heightmap puts pixels outside the usable tiles (1.." + std::to_string(layout.width - 2) + " by 1.."
                            + std::to_string(layout.height - 2) + ") from origin " + TileName(heightmap->origin));
                else
                    grid = Layout::HeightsFromImage(grid, image, heightmap->origin, heightmap->low, heightmap->high);
            }
            catch (const std::exception& e)
            {
                fail("$.terrain.heightmap.png", std::string("cannot read the heightmap: ") + e.what());
            }
        }
        for (const auto& region : layout.terrain.regions)
            grid = ApplyRegion(grid, { region.rect, region.isRelative, region.value });
        // M29 (D-3775): a shore body digs its bed and brings the banks down to it before anything settles.
        for (const auto& body : layout.water)
            if (body.shore)
                grid = ShoreRings(grid, WaterTiles(body, layout.width, layout.height), body.level);
        auto settled = SettleSlopes(MatchBorderToInterior(grid));
        for (const auto& body : layout.water)
            if (body.shore)
                settled = PinWetTiles(settled, WaterTiles(body, layout.width, layout.height), body.level);
        // M26 (D-3743): moats are cut after settling, so settling cannot fill or slope the trench.
        std::vector<TrenchCut> trenches;
        for (const auto& moat : layout.moats)
            for (const auto& rect : moat.rects)
                trenches.push_back(
                    { rect, moat.depth * kMoatStepUnits, moat.kind == MoatKind::water ? std::optional(moat.level) : std::nullopt });
        layout.settledTerrain = CutTrenches(settled, trenches);
    }

    std::vector<TileCoordsXY> PenTiles(const std::vector<TileRect>& rects)
    {
        std::vector<TileCoordsXY> tiles;
        for (const auto& rect : rects)
            for (int32_t y = rect.y0; y <= rect.y1; y++)
                for (int32_t x = rect.x0; x <= rect.x1; x++)
                    tiles.emplace_back(x, y);
        std::sort(tiles.begin(), tiles.end(), [](const TileCoordsXY& a, const TileCoordsXY& b) {
            return a.y != b.y ? a.y < b.y : a.x < b.x;
        });
        tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
        return tiles;
    }

    std::vector<TileCoordsXY> HabitatAvoidTiles(const ParkLayout& layout, const LayoutPen& pen, bool includeSloped)
    {
        auto avoid = pen.pool.has_value() ? PenTiles(pen.pool->rects) : std::vector<TileCoordsXY>{};
        const auto penTiles = PenTiles(pen.rects);
        for (const auto& tile : penTiles)
            if (includeSloped && layout.settledTerrain.slopeAt(tile) != kTileSlopeFlat)
                avoid.push_back(tile);
        const auto isInPen = [&penTiles](const TileCoordsXY& tile) {
            return std::binary_search(penTiles.begin(), penTiles.end(), tile, [](const TileCoordsXY& a, const TileCoordsXY& b) {
                return a.y != b.y ? a.y < b.y : a.x < b.x;
            });
        };
        // A walk-through pen's path (D-3744) is not habitat.
        for (const auto& path : layout.paths)
            for (const auto& tile : RunTiles(path))
                if (isInPen(tile))
                    avoid.push_back(tile);
        // M30 (D-3787): nor is the ground under a ride: a tree there would stand in the track's way.
        for (const auto& tile : RideTiles(layout))
            if (isInPen(tile))
                avoid.push_back(tile);
        return avoid;
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
