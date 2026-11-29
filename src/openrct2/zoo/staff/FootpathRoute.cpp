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
#include <unordered_set>

namespace OpenRCT2::Zoo::FootpathRoute
{
    namespace
    {
        uint64_t gNodesVisited = 0;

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

    void Explore(
        const std::vector<Node>& starts, const std::function<Visit(const Reached&)>& visit, const StepsFrom& stepsFrom,
        Waves waves, size_t maxNodes)
    {
        // Each start's wave keeps its own visited set, so a node one start reached is still reached from the others: a
        // visit that accepts a node only for some starts (a vet's patrol holds one gate of a pen) sees every start.
        std::vector<std::unordered_set<uint64_t>> seen(waves == Waves::merged ? 1 : starts.size());
        std::deque<Reached> frontier;
        size_t visited = 0;
        const auto enqueue = [&](const Reached& reached) {
            auto& seenByWave = seen[waves == Waves::merged ? 0 : reached.source];
            if (visited < maxNodes && seenByWave.insert(KeyOf(reached.node)).second)
            {
                visited++;
                gNodesVisited++;
                frontier.push_back(reached);
            }
        };
        for (size_t i = 0; i < starts.size(); i++)
            enqueue(Reached{ starts[i], 0, i, kInvalidDirection, kInvalidDirection });
        while (!frontier.empty())
        {
            const auto reached = frontier.front();
            frontier.pop_front();
            const auto next = visit(reached);
            if (next == Visit::stop)
                return;
            if (next == Visit::prune)
                continue;
            const auto steps = stepsFrom(reached.node);
            for (Direction direction = 0; direction < kNumOrthogonalDirections; direction++)
            {
                if (!steps[direction].has_value())
                    continue;
                const auto firstStep = reached.steps == 0 ? direction : reached.firstStep;
                enqueue(Reached{ *steps[direction], reached.steps + 1, reached.source, direction, firstStep });
            }
        }
    }

    uint64_t NodesVisited()
    {
        return gNodesVisited;
    }

    std::optional<Reached> Search(
        const std::vector<Node>& starts, const std::function<bool(const Reached&)>& stopAt, const StepsFrom& stepsFrom,
        size_t maxNodes)
    {
        std::optional<Reached> found;
        Explore(
            starts,
            [&](const Reached& reached) {
                if (!stopAt(reached))
                    return Visit::expand;
                found = reached;
                return Visit::stop;
            },
            stepsFrom, Waves::separate, maxNodes);
        return found;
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
