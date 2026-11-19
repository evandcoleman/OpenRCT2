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

namespace OpenRCT2::Zoo
{
    // M21 aviary flight (D-3109): a bird travels from one spot to another along a fixed segment, perch to perch, trough
    // or ground. Pure integer maths, so the sim stays deterministic and the path can be tested without a map.

    // The ceiling of an aviary above the highest ground it stands on. The roof is never simulated (D-3109); this is the
    // net's height, which the placeholder walls do not have yet.
    constexpr int32_t kAviaryCeilingRise = 12 * kCoordsZStep;
    // The most a bird may change height in one tick, and the fewest ticks any flight takes, so that a perch right
    // above the floor is still a climb and not a jump.
    constexpr int32_t kMaxFlightZStep = 8;
    constexpr uint32_t kMinFlightSteps = 24;
    // The longest leg PlanFlight plans (a leg of the whole map at the slowest bird).
    constexpr uint32_t kMaxFlightSteps = 1u << 14;
    // How high over the straight line the middle of a long leg lifts, at most.
    constexpr int32_t kMaxFlightArc = 6 * kCoordsZStep;

    struct FlightPlan
    {
        CoordsXYZ from;
        CoordsXYZ to;
        uint32_t steps{ kMinFlightSteps }; // ticks the leg takes
        int32_t arc{};                     // height of the lift over the middle of the leg, world z
        int32_t ceiling{};                 // nothing flies above this z, except a perch that stands higher
    };

    // A leg from `from` to `to` at `speedQ16` world units a tick (Q16): as many ticks as the distance asks, never fewer
    // than kMinFlightSteps, with an arc that keeps every tick's climb within kMaxFlightZStep.
    [[nodiscard]] FlightPlan PlanFlight(const CoordsXYZ& from, const CoordsXYZ& to, uint32_t speedQ16, int32_t ceiling);

    // Where the bird is `step` ticks into the leg (0 = from, plan.steps = exactly `to`).
    [[nodiscard]] CoordsXYZ FlightPosition(const FlightPlan& plan, uint32_t step);
} // namespace OpenRCT2::Zoo
