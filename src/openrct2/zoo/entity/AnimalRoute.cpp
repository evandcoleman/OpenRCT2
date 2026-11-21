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
#include "../welfare/Habitat.h"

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

    bool WaterRefuses(WaterAccess access, int32_t waterDepth)
    {
        switch (access)
        {
            case WaterAccess::dry:
                return waterDepth > 0;
            case WaterAccess::wade:
                return waterDepth >= kDeepWaterDepthZ;
            case WaterAccess::swim:
                return false;
        }
        return false;
    }

    namespace
    {
        // Breadth-first from `start`, remembering for every reached tile the first step taken. `blocks` says which
        // tiles (other than a target) the walk may not enter; `isTarget` says which tile indices end it.
        template<typename TIsTarget, typename TBlocks>
        std::optional<Direction> SearchRoute(
            const Enclosure& enclosure, const IEnclosureMapView& map, int32_t start, TIsTarget&& isTarget, TBlocks&& blocks)
        {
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
                    if (!isTarget(next) && blocks(map.contents(enclosure.tiles[next])))
                        continue;
                    firstStep[next] = current == start ? d : firstStep[current];
                    if (isTarget(next))
                        return static_cast<Direction>(firstStep[next]);
                    frontier.push_back(next);
                }
            }
            return std::nullopt;
        }

        // The tiles of the enclosure that touch `goal` across an open edge and that `access` may stand on: where a
        // walker stands to reach a goal in water it may not enter.
        std::vector<int32_t> ShoreOf(
            const Enclosure& enclosure, const IEnclosureMapView& map, const TileCoordsXY& goal, WaterAccess access)
        {
            std::vector<int32_t> shore;
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            {
                const auto neighbour = goal + TileCoordsXY{ CoordsDirectionDelta[d] };
                const auto index = IndexOf(enclosure, neighbour);
                if (index == kUnvisited || IsEdgeBlocked(map, goal, d)
                    || WaterRefuses(access, map.contents(neighbour).waterDepth) || map.contents(neighbour).hasTrough)
                    continue;
                shore.push_back(index);
            }
            return shore;
        }
    } // namespace

    std::vector<TileCoordsXY> ReachableTiles(
        const Enclosure& enclosure, const IEnclosureMapView& map, const std::vector<TileCoordsXY>& starts, WaterAccess access)
    {
        std::vector<bool> seen(enclosure.tiles.size(), false);
        std::deque<int32_t> frontier;
        const auto open = [&](int32_t index) {
            const auto contents = map.contents(enclosure.tiles[index]);
            return !WaterRefuses(access, contents.waterDepth) && !contents.hasTrack && !contents.hasTrough;
        };
        for (const auto& start : starts)
        {
            const auto index = IndexOf(enclosure, start);
            if (index != kUnvisited && !seen[index] && open(index))
            {
                seen[index] = true;
                frontier.push_back(index);
            }
        }
        while (!frontier.empty())
        {
            const auto current = frontier.front();
            frontier.pop_front();
            const auto& tile = enclosure.tiles[current];
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            {
                const auto next = IndexOf(enclosure, tile + TileCoordsXY{ CoordsDirectionDelta[d] });
                if (next == kUnvisited || seen[next] || IsEdgeBlocked(map, tile, d) || !open(next))
                    continue;
                seen[next] = true;
                frontier.push_back(next);
            }
        }
        std::vector<TileCoordsXY> reached;
        for (size_t i = 0; i < seen.size(); i++)
            if (seen[i])
                reached.push_back(enclosure.tiles[i]);
        return reached; // the enclosure's tiles are in TileOrder already
    }

    std::optional<Direction> NextStepToward(
        const Enclosure& enclosure, const IEnclosureMapView& map, const TileCoordsXY& from, const TileCoordsXY& goal,
        WaterAccess access)
    {
        const auto start = IndexOf(enclosure, from);
        const auto target = IndexOf(enclosure, goal);
        if (start == kUnvisited || target == kUnvisited || start == target)
            return std::nullopt;
        const auto closed = [access](const TileContents& contents) {
            return WaterRefuses(access, contents.waterDepth) || contents.hasTrough; // and a trough (D-3595)
        };
        // Round track supports (D-2804), unless the goal is on a support's tile: feed and drink spots sit off its
        // centre, clear of the pylon. Water the walker may not enter is never crossed (D-3590); a goal in such water is
        // met from the tile beside it.
        std::vector<int32_t> shore;
        const bool goalIsClosed = closed(map.contents(goal));
        if (goalIsClosed)
        {
            shore = ShoreOf(enclosure, map, goal, access);
            if (std::find(shore.begin(), shore.end(), start) != shore.end())
                return std::nullopt;
        }
        const auto isTarget = [&](int32_t index) {
            return goalIsClosed ? std::find(shore.begin(), shore.end(), index) != shore.end() : index == target;
        };
        if (const auto step = SearchRoute(enclosure, map, start, isTarget, [&closed](const TileContents& contents) {
                return closed(contents) || TrackBlocksAnimals(contents);
            }))
            return step;
        // When supports wall the goal off, squeeze past one (M18 review P1-C): track must never cut an animal off from
        // food or water. Track too low to pass under still blocks.
        return SearchRoute(enclosure, map, start, isTarget, [&closed](const TileContents& contents) {
            return closed(contents) || contents.hasTrack;
        });
    }
} // namespace OpenRCT2::Zoo
