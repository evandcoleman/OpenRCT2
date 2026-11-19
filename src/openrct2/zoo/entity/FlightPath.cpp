/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FlightPath.h"

#include <algorithm>
#include <cstdlib>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr int64_t kOne = 1 << 16;

        // from + (to - from) * step / steps, rounded toward `from` so a tick never overshoots.
        int32_t Lerp(int32_t from, int32_t to, uint32_t step, uint32_t steps)
        {
            return from + static_cast<int32_t>((static_cast<int64_t>(to - from) * step) / steps);
        }
    } // namespace

    FlightPlan PlanFlight(const CoordsXYZ& from, const CoordsXYZ& to, uint32_t speedQ16, int32_t ceiling)
    {
        FlightPlan plan;
        plan.from = from;
        plan.to = to;
        plan.ceiling = std::max({ ceiling, from.z, to.z });
        const auto distance = static_cast<int64_t>(std::abs(to.x - from.x)) + std::abs(to.y - from.y);
        const auto speed = std::max<int64_t>(speedQ16, 1);
        const auto byDistance = static_cast<uint32_t>(std::min<int64_t>(((distance << 16) + speed - 1) / speed, kMaxFlightSteps));
        plan.steps = std::max(kMinFlightSteps, byDistance);
        // The parabola 4t(1-t) climbs fastest at its ends, 4 * arc / steps a tick, on top of the straight rise.
        const auto rise = std::abs(to.z - from.z);
        const auto room = std::max<int32_t>(0, static_cast<int32_t>(plan.steps) * kMaxFlightZStep - rise) / 4;
        plan.arc = std::min({ kMaxFlightArc, static_cast<int32_t>(distance / 4), room });
        return plan;
    }

    CoordsXYZ FlightPosition(const FlightPlan& plan, uint32_t step)
    {
        step = std::min(step, plan.steps);
        if (step == plan.steps)
            return plan.to;
        // 4 t (1 - t) in Q16, t = step / steps.
        const int64_t t = (static_cast<int64_t>(step) << 16) / plan.steps;
        const int64_t lift = (static_cast<int64_t>(plan.arc) * ((4 * t * (kOne - t)) >> 16)) >> 16;
        const auto z = std::min(Lerp(plan.from.z, plan.to.z, step, plan.steps) + static_cast<int32_t>(lift), plan.ceiling);
        return { Lerp(plan.from.x, plan.to.x, step, plan.steps), Lerp(plan.from.y, plan.to.y, step, plan.steps), z };
    }
} // namespace OpenRCT2::Zoo
