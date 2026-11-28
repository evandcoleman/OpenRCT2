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
#include "TerrainGrid.h"

#include <cstddef>
#include <span>
#include <vector>

namespace OpenRCT2::Zoo::Layout
{
    // M29 (D-3778): how a reserved building footprint is filled with large scenery pieces. Pure: it knows tiles, not the map.

    // A wall on `edge` of `tile` (0 = -x, 1 = +y, 2 = +x, 3 = -y, the builder's edges).
    struct FootprintWall
    {
        TileCoordsXY tile;
        Direction edge{};

        bool operator==(const FootprintWall&) const = default;
    };

    struct FootprintPlacement
    {
        // Where the piece is placed: the tile its first (offset 0,0) tile stands on.
        TileCoordsXY tile;
        // Index into the piece shapes given to PlanFootprint.
        size_t piece{};

        bool operator==(const FootprintPlacement&) const = default;
    };

    struct FootprintPlan
    {
        std::vector<FootprintPlacement> pieces;
        // Tiles no piece covers, row-major.
        std::vector<TileCoordsXY> leftover;
        // The outer boundary edges of the leftover tiles: edges whose far side is outside the rectangle.
        std::vector<FootprintWall> walls;
    };

    // A piece's shape: the offsets, in tiles, of each tile it covers from its origin tile (so (0,0) is among them). The game
    // rotates them by the placement direction with CoordsXY::rotate.
    using FootprintShape = std::vector<TileCoordsXY>;

    // Fills `rect` minus `carved` (tiles a house keeps). Scans row-major; at each free tile the largest piece that fits whole
    // (inside the rectangle, on free tiles, rotated by `facing`) goes down, and a tile nothing fits is left over. Pieces of
    // equal size are tried in the order given.
    FootprintPlan PlanFootprint(
        const TileRect& rect, std::span<const TileCoordsXY> carved, std::span<const FootprintShape> pieces, Direction facing);
} // namespace OpenRCT2::Zoo::Layout
