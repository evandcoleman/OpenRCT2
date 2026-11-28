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

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace OpenRCT2::Zoo::Layout
{
    // M29 (D-3777): where scenery goes when a layout scatters it over a region. Pure: no map, no game RNG. The same request
    // always plans the same items.

    struct ScatterObjectSpec
    {
        uint32_t weight{};
        // The object cannot stand on a sloped tile (SmallSceneryFlag::requiresFlatSurface).
        bool isFlatOnly{};
    };

    struct ScatterRequest
    {
        // The region's tiles. Planned in row-major order whatever the order given, duplicates once.
        std::span<const TileCoordsXY> tiles;
        std::span<const ScatterObjectSpec> objects;
        // The chance a tile gets an item, 0 < density <= 1. A density of 1 fills every eligible tile.
        double density{};
        // The seed of the local generator (splitmix64) the plan is drawn from.
        uint32_t seed{};
        // Tiles that get nothing.
        std::span<const TileCoordsXY> blocked;
        // Tiles that get nothing, and nor does anything within `margin` (Chebyshev, in tiles) of them.
        std::span<const TileCoordsXY> avoid;
        int32_t margin{};
        // Whether the ground of a tile is flat.
        std::function<bool(const TileCoordsXY&)> isFlat;
    };

    struct ScatterItem
    {
        TileCoordsXY tile;
        // Index into ScatterRequest::objects.
        size_t object{};
        Direction facing{};
        // Where a quarter-tile object stands (0..3); a full-tile object ignores it.
        uint8_t quadrant{};

        bool operator==(const ScatterItem&) const = default;
    };

    // One item per eligible tile at most, row-major. A tile is eligible when it is in the region, outside `blocked`, outside `avoid` and its
    // margin, and some object with a weight can stand on it (a flat-only object needs a flat tile). Every tile draws the
    // same number of values from the generator whether or not it is eligible, so avoiding or levelling one tile never
    // changes what lands on another.
    std::vector<ScatterItem> PlanScatter(const ScatterRequest& request);
} // namespace OpenRCT2::Zoo::Layout
