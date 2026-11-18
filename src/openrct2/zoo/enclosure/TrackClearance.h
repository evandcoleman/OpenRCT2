/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdint>

/**
 * Ride track over a pen (M18, D-2805). Track whose underside is at or above a pen tile's clearance passes overhead:
 * the tile stays in the pen. Lower track is inside the pen and breaks it, as before (D-2810). A track element's base
 * is its underside, a hanging car's included: OpenRCT2 places suspended track (the suspended monorail, the chairlift)
 * with the car's space inside the element.
 */
namespace OpenRCT2::Zoo
{
    // Headroom kept between the tallest thing in a pen and a ride's underside.
    constexpr int32_t kRideHeadroom = 16;
    // The standing height of a species whose object gives none.
    constexpr int32_t kDefaultStandingHeight = 32;

    // The lowest track underside that clears a pen tile: its surface, raised to the higher of the tallest barrier top on
    // the tile (world z; 0 when it has no barrier) and the tallest standing animal (height above the surface), plus
    // headroom.
    [[nodiscard]] int32_t PenClearanceZ(int32_t surfaceZ, int32_t tallestBarrierTopZ, int32_t tallestStandingHeight);
} // namespace OpenRCT2::Zoo
