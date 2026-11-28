/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "IEnclosureMapView.h"

#include <cstdint>
#include <optional>

namespace OpenRCT2::Zoo
{
    // A moat is a trench (dry) or a flooded strip (water) beside a pen, standing in for a fence on that edge (M26, D-3736).
    enum class MoatKind : uint8_t
    {
        dry,
        water,
    };

    // A dry moat drops at least two land steps from the pen's edge to the far side's edge.
    constexpr int32_t kMoatMinDropZ = 4 * kCoordsZStep;
    // How far a guest standing past a moat can be and still view across it, in tiles of moat (D-3740).
    constexpr int32_t kMoatViewReach = 2;

    /**
     * The moat on the edge between `from` (the pen side) and its neighbour in `direction`, if any (D-3736). One-sided: the
     * same edge seen from the other tile is not a moat unless that tile is the high side of another drop.
     * - water: the far tile is flooded at least kDeepWaterDepthZ and the pen tile is not.
     * - dry: the far tile is not deep water and min(`from`'s edge corners) - max(the far edge's corners) >= kMoatMinDropZ.
     * An edge on the map border is never a moat. Pure: depends only on the view.
     */
    [[nodiscard]] std::optional<MoatKind> MoatOnEdge(const IEnclosureMapView& view, const TileCoordsXY& from, Direction direction);
} // namespace OpenRCT2::Zoo
