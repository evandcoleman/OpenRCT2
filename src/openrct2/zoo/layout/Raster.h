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
#include <span>
#include <vector>

namespace OpenRCT2::Zoo::Layout
{
    // M29 (D-3774): the tiles a polygon covers, as a pure function. Vertices are tile corners, so tile (x, y) spans
    // [x, x+1] on both axes. A tile is covered when its centre is inside by even-odd crossing, in exact integer
    // arithmetic (coordinates are doubled, so the centre is (2x+1, 2y+1) and a vertex is (2vx, 2vy)). The ray runs toward
    // +x and each edge's y-interval is half-open, so neither the ring's orientation nor its start vertex changes the
    // result. A centre exactly on an edge counts as inside when the polygon lies to its east and outside when it lies
    // to its west.
    //
    // The tiles come back row-major, clipped to 0..width-1 by 0..height-1. A ring of fewer than 3 vertices covers nothing.
    std::vector<TileCoordsXY> RasterisePolygon(std::span<const TileCoordsXY> ring, int32_t width, int32_t height);
} // namespace OpenRCT2::Zoo::Layout
