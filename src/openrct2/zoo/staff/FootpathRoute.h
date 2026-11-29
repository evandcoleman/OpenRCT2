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

    // A node a search reached: how many steps from the nearest start, which start (an index into the starts), and
    // the direction of the search's last step onto it (kInvalidDirection on a start).
    struct Reached
    {
        Node node;
        uint32_t steps{};
        size_t source{};
        Direction cameFrom{ kInvalidDirection };
    };

    // The most path elements one search visits. A 160x160 park has at most 25,600 path tiles a level; bridges add a few
    // more, so this covers any park the game builds with room to spare, and bounds the cost of a search on a bigger one.
    inline constexpr size_t kMaxNodes = 65536;

    /**
     * Breadth-first search from every node in `starts` at once over `stepsFrom`: the first node `stopAt` accepts, in
     * order of steps from the nearest start. Starts are taken in order and directions in order 0-3, so the result is
     * the same on every run. nullopt when no node is accepted within `maxNodes` visited nodes (M29c).
     */
    [[nodiscard]] std::optional<Reached> Search(
        const std::vector<Node>& starts, const std::function<bool(const Reached&)>& stopAt, const StepsFrom& stepsFrom,
        size_t maxNodes = kMaxNodes);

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
