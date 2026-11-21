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
#include "WaterAccess.h"

#include <optional>
#include <vector>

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
     *
     * `access` keeps the route out of water the walker may not enter (D-3590): a `dry` walker's route uses no flooded
     * tile, and toward a goal that is itself flooded it ends on a dry tile beside it (nullopt once the walker is on
     * one); a `wade` walker's route uses no deep tile. A `swim` walker (the default) goes anywhere.
     */
    std::optional<Direction> NextStepToward(
        const Enclosure& enclosure, const IEnclosureMapView& map, const TileCoordsXY& from, const TileCoordsXY& goal,
        WaterAccess access = WaterAccess::swim);

    /**
     * The enclosure's tiles a walker with `access` can reach on foot from any of `starts` (themselves included, when
     * they are tiles of it): across open edges, never into water `access` refuses, round ride track low enough to
     * block. Sorted in TileOrder, so a caller can binary-search it. A start in refused water reaches nothing (D-3590).
     */
    std::vector<TileCoordsXY> ReachableTiles(
        const Enclosure& enclosure, const IEnclosureMapView& map, const std::vector<TileCoordsXY>& starts, WaterAccess access);

    // Whether `access` may not enter a tile holding water this deep.
    [[nodiscard]] bool WaterRefuses(WaterAccess access, int32_t waterDepth);
} // namespace OpenRCT2::Zoo
