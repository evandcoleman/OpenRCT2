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
 * (D-2826) walks round it: every position on the tile keeps at least the clearance from the support's anchor, the
 * pylon's half-width plus half the animal's body. The walk ramps out to a lane beside the anchor (one unit aside per two
 * ahead), passing on the side away from it, or on the travel direction's right when the anchor is on the centre line,
 * and comes back diagonally to the next tile's entry point on the centre line. Every unit is checked against the
 * clearance. Integer and stateless: the
 * next position follows from the current one alone, so nothing new is saved and every peer walks the same lane.
 */
namespace OpenRCT2::Zoo
{
    // The drawn pole and base plate either side of the anchor; their paint bounding box is a point (D-2827).
    constexpr int32_t kPylonHalfExtent = 2;
    // The widest clearance a one-tile crossing keeps while still entering and leaving on the centre line.
    constexpr int32_t kMaxLaneClearance = 8;

    // About half an animal's body width, taking the body as a quarter as wide as the animal stands tall; at least 1.
    [[nodiscard]] int32_t BodyHalfWidth(int32_t standingHeight);

    // How far from a support's anchor an animal of this standing height keeps.
    [[nodiscard]] int32_t FootingClearance(int32_t standingHeight);

    // How far beside the anchor the lane runs, `ahead` units before (or past) it: the clearance, ramping down to the
    // centre line at the tile's edges one unit aside per two ahead.
    [[nodiscard]] int32_t LaneOffset(int32_t ahead, int32_t clearance);

    // The position after `units` world units of walking across `footing` toward `travel`, from `position` on it,
    // round the support anchored at `anchor` (world coordinates) at `clearance`. Each unit moves one axis by one, so the
    // step is `units` long (Manhattan); a unit that would leave the footing tile is the last.
    [[nodiscard]] CoordsXY LaneStep(
        const CoordsXY& position, const TileCoordsXY& footing, const CoordsXY& anchor, Direction travel, int32_t clearance,
        int32_t units);
} // namespace OpenRCT2::Zoo
