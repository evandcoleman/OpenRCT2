/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <openrct2/world/Location.hpp>

#include <cstdint>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace OpenRCT2::ZooTest
{
    // M29 (D-3776): a z-aware walk over the real path elements of the loaded map. A guest steps from one path element to
    // the next across a connected edge only when the heights allow it: the same z on flat pieces, or a ramp met at the
    // end it climbs from (the engine's own FootpathIsZAndDirectionValid, which the guest pathfinder uses). A bridge deck
    // that meets its landings at the wrong height therefore leaves its two ends unreachable from each other, which a
    // walk over tiles alone would not notice.

    // One path element: its tile and its base height in land units.
    struct PathNode
    {
        TileCoordsXY tile;
        int32_t baseHeight{};

        bool operator<(const PathNode& other) const
        {
            return std::tie(tile.y, tile.x, baseHeight) < std::tie(other.tile.y, other.tile.x, other.baseHeight);
        }
        bool operator==(const PathNode&) const = default;
    };

    // Every path element on `tile`, lowest first.
    std::vector<PathNode> PathNodesAt(const TileCoordsXY& tile);

    // Every path element a guest can walk to from `start`, `start` included.
    std::set<PathNode> ReachableFrom(const PathNode& start);

    // The tiles of everything reachable from every path element on `start`.
    std::set<std::pair<int32_t, int32_t>> ReachableTiles(const TileCoordsXY& start);
} // namespace OpenRCT2::ZooTest
