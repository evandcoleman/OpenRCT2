/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalRoute.h"

#include "../../world/Map.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureRegistry.h"

#include <algorithm>
#include <deque>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr int32_t kUnvisited = -1;

        // Index of `tile` in the enclosure's sorted tile list, or -1.
        int32_t IndexOf(const Enclosure& enclosure, const TileCoordsXY& tile)
        {
            const auto it = std::lower_bound(enclosure.tiles.begin(), enclosure.tiles.end(), tile, TileOrder{});
            if (it == enclosure.tiles.end() || *it != tile)
                return kUnvisited;
            return static_cast<int32_t>(it - enclosure.tiles.begin());
        }
    } // namespace

    std::optional<Direction> NextStepToward(
        const Enclosure& enclosure, const IEnclosureMapView& map, const TileCoordsXY& from, const TileCoordsXY& goal)
    {
        const auto start = IndexOf(enclosure, from);
        const auto target = IndexOf(enclosure, goal);
        if (start == kUnvisited || target == kUnvisited || start == target)
            return std::nullopt;

        // Breadth-first from `from`, remembering for every reached tile the first step taken.
        std::vector<int32_t> firstStep(enclosure.tiles.size(), kUnvisited);
        firstStep[start] = kNumOrthogonalDirections; // visited, no step
        std::deque<int32_t> frontier{ start };
        while (!frontier.empty())
        {
            const auto current = frontier.front();
            frontier.pop_front();
            const auto& tile = enclosure.tiles[current];
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            {
                const auto next = IndexOf(enclosure, tile + TileCoordsXY{ CoordsDirectionDelta[d] });
                if (next == kUnvisited || firstStep[next] != kUnvisited || IsEdgeBlocked(map, tile, d))
                    continue;
                // Round a track support (D-2804), unless the goal is on its tile: feed and drink spots sit off its
                // centre, clear of the pylon.
                if (next != target && TrackBlocksAnimals(map.contents(enclosure.tiles[next])))
                    continue;
                firstStep[next] = current == start ? d : firstStep[current];
                if (next == target)
                    return static_cast<Direction>(firstStep[next]);
                frontier.push_back(next);
            }
        }
        return std::nullopt;
    }
} // namespace OpenRCT2::Zoo
