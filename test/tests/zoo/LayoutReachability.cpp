/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "LayoutReachability.h"

#include <algorithm>
#include <optional>
#include <openrct2/world/Footpath.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>

namespace OpenRCT2::ZooTest
{
    namespace
    {
        // A ramp is one land step (two units) high.
        constexpr int32_t kRampRise = 2;

        // Direction: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
        TileCoordsXY Across(const TileCoordsXY& tile, Direction edge)
        {
            constexpr TileCoordsXY kStep[4] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };
            return { tile.x + kStep[edge].x, tile.y + kStep[edge].y };
        }

        const PathElement* ElementAt(const PathNode& node)
        {
            for (const auto* path : TileElementsView<PathElement>(node.tile))
                if (path->baseHeight == node.baseHeight)
                    return path;
            return nullptr;
        }

        // The height a guest leaving `path` toward `direction` is at, or nothing when the piece cannot be left that way (a
        // ramp is left only at either end).
        std::optional<int32_t> ExitHeight(const PathElement& path, Direction direction)
        {
            if (!path.isSloped())
                return path.baseHeight;
            if (path.getSlopeDirection() == direction)
                return path.baseHeight + kRampRise;
            if (DirectionReverse(path.getSlopeDirection()) == direction)
                return path.baseHeight;
            return std::nullopt;
        }
    } // namespace

    std::vector<PathNode> PathNodesAt(const TileCoordsXY& tile)
    {
        std::vector<PathNode> nodes;
        for (const auto* path : TileElementsView<PathElement>(tile))
            nodes.push_back({ tile, path->baseHeight });
        std::sort(nodes.begin(), nodes.end());
        return nodes;
    }

    std::set<PathNode> ReachableFrom(const PathNode& start)
    {
        std::set<PathNode> seen{ start };
        std::vector<PathNode> open{ start };
        while (!open.empty())
        {
            const auto node = open.back();
            open.pop_back();
            const auto* path = ElementAt(node);
            if (path == nullptr)
                continue;
            for (Direction direction = 0; direction < 4; direction++)
            {
                if ((path->getEdges() & (1u << direction)) == 0)
                    continue;
                const auto exitHeight = ExitHeight(*path, direction);
                if (!exitHeight.has_value())
                    continue;
                const auto next = Across(node.tile, direction);
                for (const auto* candidate : TileElementsView<PathElement>(next))
                {
                    if (!FootpathIsZAndDirectionValid(*candidate, *exitHeight, direction))
                        continue;
                    const PathNode nextNode{ next, candidate->baseHeight };
                    if (seen.insert(nextNode).second)
                        open.push_back(nextNode);
                }
            }
        }
        return seen;
    }

    std::set<std::pair<int32_t, int32_t>> ReachableTiles(const TileCoordsXY& start)
    {
        std::set<std::pair<int32_t, int32_t>> tiles;
        for (const auto& node : PathNodesAt(start))
            for (const auto& reached : ReachableFrom(node))
                tiles.emplace(reached.tile.x, reached.tile.y);
        return tiles;
    }
} // namespace OpenRCT2::ZooTest
