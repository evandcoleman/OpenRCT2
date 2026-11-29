/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Walking distance over the footpath graph (M29c): the vet's patient choice and route.

#include "FootpathRoute.h"

#include "../../world/Footpath.h"
#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/PathElement.h"

#include <deque>
#include <unordered_map>

namespace OpenRCT2::Zoo::FootpathRoute
{
    namespace
    {
        // A ramp is one land step (two units) high.
        constexpr int32_t kRampRise = 2;
        constexpr TileCoordsXY kStep[kNumOrthogonalDirections] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };

        uint64_t KeyOf(const Node& node)
        {
            return (static_cast<uint64_t>(static_cast<uint32_t>(node.x)) << 32)
                | (static_cast<uint64_t>(static_cast<uint16_t>(node.y)) << 16) | static_cast<uint16_t>(node.z);
        }

        const PathElement* ElementAt(const Node& node)
        {
            for (const auto* path : TileElementsView<PathElement>(TileCoordsXY{ node.x, node.y }))
                if (path->baseHeight == node.z && !path->isGhost())
                    return path;
            return nullptr;
        }

        // The height a walker leaving `path` toward `direction` is at, or nothing when the piece cannot be left that way.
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

        std::optional<Node> StepAcross(const Node& node, const PathElement& path, Direction direction)
        {
            if ((path.getEdges() & (1u << direction)) == 0)
                return std::nullopt;
            const auto exitHeight = ExitHeight(path, direction);
            if (!exitHeight.has_value())
                return std::nullopt;
            const TileCoordsXY next{ node.x + kStep[direction].x, node.y + kStep[direction].y };
            if (!MapIsLocationValid(next.toCoordsXY()))
                return std::nullopt;
            for (const auto* candidate : TileElementsView<PathElement>(next))
            {
                if (candidate->isGhost() || !FootpathIsZAndDirectionValid(*candidate, *exitHeight, direction))
                    continue;
                if (!MapIsLocationOwned({ next.toCoordsXY(), candidate->getBaseZ() }))
                    return std::nullopt;
                return Node{ next.x, next.y, candidate->baseHeight };
            }
            return std::nullopt;
        }

    } // namespace

    std::optional<Reached> Search(
        const std::vector<Node>& starts, const std::function<bool(const Reached&)>& stopAt, const StepsFrom& stepsFrom,
        size_t maxNodes)
    {
        std::unordered_map<uint64_t, Reached> seen;
        std::deque<Node> frontier;
        for (size_t i = 0; i < starts.size(); i++)
            if (seen.size() < maxNodes && seen.emplace(KeyOf(starts[i]), Reached{ starts[i], 0, i, kInvalidDirection }).second)
                frontier.push_back(starts[i]);
        while (!frontier.empty())
        {
            const auto reached = seen.at(KeyOf(frontier.front()));
            frontier.pop_front();
            if (stopAt(reached))
                return reached;
            const auto steps = stepsFrom(reached.node);
            for (Direction direction = 0; direction < kNumOrthogonalDirections; direction++)
            {
                const auto& next = steps[direction];
                if (!next.has_value() || seen.size() >= maxNodes)
                    continue;
                if (seen.emplace(KeyOf(*next), Reached{ *next, reached.steps + 1, reached.source, direction }).second)
                    frontier.push_back(*next);
            }
        }
        return std::nullopt;
    }

    Steps StaffStepsFrom(const Node& node)
    {
        Steps steps{};
        const auto* path = ElementAt(node);
        if (path == nullptr)
            return steps;
        for (Direction direction = 0; direction < kNumOrthogonalDirections; direction++)
            steps[direction] = StepAcross(node, *path, direction);
        return steps;
    }

    Steps StaffStepsInto(const Node& node)
    {
        Steps steps{};
        for (Direction direction = 0; direction < kNumOrthogonalDirections; direction++)
        {
            const TileCoordsXY from{ node.x + kStep[direction].x, node.y + kStep[direction].y };
            if (!MapIsLocationValid(from.toCoordsXY()))
                continue;
            for (const auto* path : TileElementsView<PathElement>(from))
            {
                const Node candidate{ from.x, from.y, path->baseHeight };
                if (!path->isGhost() && StepAcross(candidate, *path, DirectionReverse(direction)) == node)
                {
                    steps[direction] = candidate;
                    break;
                }
            }
        }
        return steps;
    }
} // namespace OpenRCT2::Zoo::FootpathRoute
