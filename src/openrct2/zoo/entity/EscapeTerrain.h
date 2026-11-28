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
#include "../enclosure/EnclosureDetector.h"
#include "WaterAccess.h"

#include <cstdint>

namespace OpenRCT2::Zoo
{
    // An escaped animal won't climb, drop or wade more than this between neighbouring tiles (world z).
    constexpr int32_t kEscapeMaxClimb = 16;

    /**
     * Whether an escaped animal may step from `from` onto its neighbour `to` (D-1006, D-1012): the tile
     * is in the park, no barrier blocks the edge, the ground is within the climb limit, the water is
     * no deeper than it, and nothing built stands there (ride track, stations and stalls, track
     * supports (M18), entrances, large scenery). Ground-level footpaths stay walkable. Walls weaker than `barrierStrength` (the
     * species' requirement) do not stop it (D-1406). Deep water stops everyone but a swimmer (`access`, M26, D-3739); the
     * default is a keeper's, who never swims.
     */
    [[nodiscard]] bool CanEscapeeStep(
        const IEnclosureMapView& map, const TileCoordsXY& from, const TileCoordsXY& to, Direction direction,
        uint8_t barrierStrength = kMinAnimalBarrierStrength, WaterAccess access = WaterAccess::dry);
} // namespace OpenRCT2::Zoo
