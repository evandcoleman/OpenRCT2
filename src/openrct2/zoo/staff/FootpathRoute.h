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

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace OpenRCT2::Zoo::FootpathRoute
{
    // A node of the footpath graph is one path element: its tile and base height (land units, as Staff::nextLoc / 8).
    using Node = TileCoordsXYZ;

    // The node one step away from `node` in each direction (0 = -x, 1 = +y, 2 = +x, 3 = -y), or nothing.
    using Steps = std::array<std::optional<Node>, kNumOrthogonalDirections>;
    using StepsFrom = std::function<Steps(const Node& node)>;

    // A node a search reached: which start's wave reached it (an index into the starts), how many steps from it, and
    // the directions of the search's first step out of the start and last step onto the node (both kInvalidDirection
    // on a start).
    struct Reached
    {
        Node node;
        uint32_t steps{};
        size_t source{};
        Direction cameFrom{ kInvalidDirection };
        Direction firstStep{ kInvalidDirection };
    };

    // Whether each start's wave keeps its own visited set (a node is reached once per start) or all share one (a node is
    // reached once, from the nearest start).
    enum class Waves : uint8_t
    {
        separate,
        merged,
    };

    // What a search does with a node it reached: go on past it, go on but not past it, or end.
    enum class Visit : uint8_t
    {
        expand,
        prune,
        stop,
    };

    // The most path elements one search visits. A 160x160 park has at most 25,600 path tiles a level; bridges add a few
    // more, so this covers any park the game builds with room to spare, and bounds the cost of a search on a bigger one.
    inline constexpr size_t kMaxNodes = 65536;

    /**
     * Breadth-first search from every node in `starts` at once over `stepsFrom`: the first (node, start) `stopAt`
     * accepts, in order of steps from that start. Each start's wave visits a node once, so a node is offered to
     * `stopAt` once per start that reaches it, nearest start first. Starts are taken in order and directions in order
     * 0-3, so the result is the same on every run. nullopt when nothing is accepted within `maxNodes` visits, counted
     * over all starts (M29c).
     */
    [[nodiscard]] std::optional<Reached> Search(
        const std::vector<Node>& starts, const std::function<bool(const Reached&)>& stopAt, const StepsFrom& stepsFrom,
        size_t maxNodes = kMaxNodes);

    /**
     * The same breadth-first search, offering every (node, start) it reaches to `visit` in the same order and going on
     * as `visit` says: past the node, not past it, or no further. Nodes come in order of steps from their start, so all
     * nodes `n` steps out come before any `n + 1` steps out. With merged waves each node is offered once, for the
     * nearest start (M29c).
     */
    void Explore(
        const std::vector<Node>& starts, const std::function<Visit(const Reached&)>& visit, const StepsFrom& stepsFrom,
        Waves waves = Waves::separate, size_t maxNodes = kMaxNodes);

    // How many nodes searches have visited since the program started. Instrumentation for tests that bound the cost of
    // routing (M29c); nothing in the game reads it.
    [[nodiscard]] uint64_t NodesVisited();

    /**
     * The loaded map's footpath graph as a staff member walks it (Peep::PerformNextAction): out of a path element by
     * one of its edges (banners ignored, as for all staff), a ramp only at either end, onto a non-ghost path element
     * on owned land that FootpathIsZAndDirectionValid accepts from that height. A node with no path element is a dead
     * end.
     */
    [[nodiscard]] Steps StaffStepsFrom(const Node& node);

    /**
     * The same graph walked backwards: [d] is the path element on the tile in direction d from which a staff member
     * steps onto `node` (stepping the reverse of d). A search over it from a goal finds who is nearest the goal on
     * foot, and the step each of them takes toward it is the reverse of the search's last step onto them.
     */
    [[nodiscard]] Steps StaffStepsInto(const Node& node);
} // namespace OpenRCT2::Zoo::FootpathRoute
