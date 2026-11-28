/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../world/Location.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace OpenRCT2::World::MapGenerator
{
    class HeightMap;
}

namespace OpenRCT2::Zoo::Layout
{
    // M25 (D-3701): the pure terrain model behind a data-driven park layout. Every function takes and returns values;
    // nothing here touches the game state. Heights are land-height units (2 per one-step slope, as
    // LandSetHeightAction takes them) and must be even.

    // Inclusive tile rectangle.
    struct TileRect
    {
        int32_t x0{};
        int32_t y0{};
        int32_t x1{};
        int32_t y1{};
    };

    // One land height per tile of the whole map, border tiles included (the border is never written by the builder, but
    // it is a neighbour of the tiles next to it).
    struct HeightGrid
    {
        int32_t width{};
        int32_t height{};
        std::vector<uint8_t> cells;

        static HeightGrid Flat(int32_t width, int32_t height, uint8_t landHeight);

        bool contains(const TileCoordsXY& tile) const;
        uint8_t at(const TileCoordsXY& tile) const;
    };

    // A region edit: set every tile of `rect` to an absolute height, or move it by `value` units (may be negative).
    // The result is clamped to the engine's land-height range and floored to even.
    struct RegionEdit
    {
        TileRect rect;
        bool isRelative{};
        int32_t value{};
    };

    HeightGrid ApplyRegion(const HeightGrid& grid, const RegionEdit& edit);

    // Maps a greyscale pixel linearly from `low` (v=0) to `high` (v=255), floored to even. Requires low <= high, both
    // even; throws std::invalid_argument otherwise. (The map generator's own mapping wraps a uint8_t; this one does not.)
    uint8_t HeightFromGreyscale(uint8_t value, int32_t low, int32_t high);

    // Stamps a decoded heightmap onto `grid`. Pixel (x, y) lands on the tile the map generator puts it on, offset so
    // that pixel (0, 0) sits on `origin`: tile (origin.x + y, origin.y + x). Pixels that fall outside the grid are
    // ignored (the layout validator reports those).
    HeightGrid HeightsFromImage(
        const HeightGrid& grid, const World::MapGenerator::HeightMap& image, const TileCoordsXY& origin, int32_t low,
        int32_t high);

    // Per-tile surface slope (kTileSlope* bits, as SurfaceElement::setSlope takes them) plus the settled heights.
    struct TerrainGrid
    {
        HeightGrid height;
        std::vector<uint8_t> slope;

        uint8_t slopeAt(const TileCoordsXY& tile) const;
    };

    // The engine's weak smoothing, as a pure function (smoothTileWeak): a corner is raised when any of the three tiles
    // that share it is higher; a tile with all four corners raised becomes one step higher and flat, repeated until
    // nothing changes. Drops of more than one step stay cliffs on the high side. Border tiles stay flat.
    TerrainGrid SettleSlopes(const HeightGrid& grid);

    // M26 (D-3743): a moat's trench. Every tile of `rect` ends up flat at `depth` land-height units below `from` (below the
    // tile's own settled height when `from` is empty).
    struct TrenchCut
    {
        TileRect rect;
        int32_t depth{};
        std::optional<int32_t> from;
    };

    // The terrain with the trenches cut after settling, so settling cannot fill or slope them: a one-tile pit would
    // otherwise fill back to its neighbours. Tiles outside the grid's interior are left alone; a floor below zero is
    // clamped to the lowest even height.
    TerrainGrid CutTrenches(const TerrainGrid& settled, const std::vector<TrenchCut>& cuts);

    // M29 (D-3775): shore smoothing for a water body at `level`, run on the heights before settling. Every wet tile is dug
    // to `level - 2`. Land then comes down toward it one ring at a time, ring k being the tiles k steps (Chebyshev, so
    // diagonals count) from the nearest wet tile: its height is at most `level + 2 * (k - 1)`, and never raised. The rings
    // stop at the first one nothing falls in. Wet tiles on the map border are left alone.
    //
    // Settling then raises the wet edge tiles' corners to meet the bank (one step per tile, as the engine does), which is
    // what makes the bank smooth: ring 1 sits at the water level and every ring above it is one step higher than the last.
    HeightGrid ShoreRings(const HeightGrid& grid, const std::vector<TileCoordsXY>& wetTiles, int32_t level);

    // The terrain with every wet tile that settling lifted above `level - 2` (a channel one tile wide has banks on both
    // sides, so all four corners are raised) put back to `level - 2` and flat, and the slopes of the tiles around them
    // re-derived from the final heights. Wet tiles settling left alone keep their slope, which rises toward the bank.
    TerrainGrid PinWetTiles(const TerrainGrid& settled, const std::vector<TileCoordsXY>& wetTiles, int32_t level);
} // namespace OpenRCT2::Zoo::Layout
