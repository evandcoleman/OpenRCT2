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

#include <optional>

namespace OpenRCT2::Zoo
{
    struct Enclosure;
    class IEnclosureMapView;

    /**
     * Direction of the first tile step on a shortest route from `from` to `goal` that stays
     * on the enclosure's tiles, crosses only unblocked edges and goes round ride track supports
     * (M18, D-2804; the goal's own tile excepted) (breadth-first, neighbours in direction
     * order, so the result is deterministic). nullopt when `from == goal` or
     * the goal cannot be reached. Cost is bounded by the enclosure's tile count.
     */
    std::optional<Direction> NextStepToward(
        const Enclosure& enclosure, const IEnclosureMapView& map, const TileCoordsXY& from, const TileCoordsXY& goal);
} // namespace OpenRCT2::Zoo
