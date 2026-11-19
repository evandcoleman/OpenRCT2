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

/**
 * The lane an animal takes across a footing tile (M18, D-2827). A trip that has to squeeze past a track support
 * (D-2826) walks a path round it: from where it is, to a waypoint beside the anchor, to the exit point on the route's
 * exit edge (its middle, or the nearest point along it a unit beyond the clearance), and one unit on into the next
 * tile. The first leg runs at 45 degrees and then along an axis; the second runs along an axis and then at 45 degrees.
 * Each rule depends only on what is left of the leg, so from any point on a path the rest of it is the same path.
 *
 * The waypoint is the first of a fixed list (straight on, then beside, before and after the anchor on the side with
 * more room, then the other side, then every point of the tile nearest first) whose path keeps the clearance; with
 * none, the path that keeps furthest from the anchor. A step never makes the best path's clearance worse, its place in
 * the list later, or what is left of it longer, so the walk never repeats a position and always arrives. Every path
 * point lies inside the tile, so the walk leaves only from the exit point, through the exit edge.
 *
 * Integer and stateless: the next position follows from the current one, the route and the anchor, so nothing new is
 * saved and every peer walks the same lane.
 */
namespace OpenRCT2::Zoo
{
    // The drawn pole and base plate either side of the anchor; their paint bounding box is a point (D-2827).
    constexpr int32_t kPylonHalfExtent = 2;
    // The widest clearance kept: a support's anchor is at least four units from every tile edge.
    constexpr int32_t kMaxLaneClearance = 8;

    // About half an animal's body width, taking the body as a quarter as wide as the animal stands tall; at least 1.
    [[nodiscard]] int32_t BodyHalfWidth(int32_t standingHeight);

    // How far from a support's anchor an animal of this standing height keeps.
    [[nodiscard]] int32_t FootingClearance(int32_t standingHeight);

    // The position after `units` world units of walking across `footing` toward `travel`, from `position` on it,
    // round the support anchored at `anchor` (world coordinates) at `clearance`. Each unit moves one axis by one, so
    // the step is `units` long (Manhattan); the unit that leaves the tile, from the exit point into the next tile, is
    // the last.
    [[nodiscard]] CoordsXY LaneStep(
        const CoordsXY& position, const TileCoordsXY& footing, const CoordsXY& anchor, Direction travel, int32_t clearance,
        int32_t units);
} // namespace OpenRCT2::Zoo
