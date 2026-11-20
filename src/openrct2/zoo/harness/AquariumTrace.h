/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M24 (D-3006, D-3409; moved from the tests for the m24 tour, M24c): per-tick traces of a peep around the aquarium and the rules they must keep. A peep moves at most
// one tile a tick while visible, is hidden only in the states that own the building, and every hidden span starts and
// ends at a door tile with no flicker.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include "../../Identifiers.h"
#include "../../entity/Peep.h"
#include "../../world/Location.hpp"
#include <string>
#include <vector>

namespace OpenRCT2::Zoo
{
    struct PeepSample
    {
        uint32_t tick{};
        CoordsXYZ position;
        PeepState state{};
        RideId ride{ RideId::GetNull() }; // the peep's current ride

        [[nodiscard]] bool visible() const
        {
            return position.x != kLocationNull;
        }
    };

    using PeepTrace = std::vector<PeepSample>;

    inline PeepSample SamplePeep(uint32_t tick, const Peep& peep)
    {
        return { tick, peep.getLocation(), peep.state, peep.currentRide };
    }

    // Visible steps longer than one tile in a tick.
    inline std::vector<std::string> TeleportsIn(const PeepTrace& trace)
    {
        std::vector<std::string> found;
        for (size_t i = 1; i < trace.size(); i++)
        {
            const auto& a = trace[i - 1];
            const auto& b = trace[i];
            if (!a.visible() || !b.visible())
                continue;
            if (std::abs(a.position.x - b.position.x) > kCoordsXYStep || std::abs(a.position.y - b.position.y) > kCoordsXYStep)
                found.push_back("jump at tick " + std::to_string(b.tick));
        }
        return found;
    }

    /**
     * Hidden spans that break the rules: hidden in a state `mayHide` refuses, a span whose last visible sample before
     * or first after is off every `doors` tile, or a span shorter than `minHiddenTicks` (a flicker). A span still open
     * at the end of the trace is only checked at its start.
     */
    inline std::vector<std::string> HiddenSpanFaults(
        const PeepTrace& trace, const std::vector<TileCoordsXY>& doors, const std::function<bool(PeepState)>& mayHide,
        uint32_t minHiddenTicks)
    {
        std::vector<std::string> found;
        const auto atDoor = [&doors](const PeepSample& s) {
            const TileCoordsXY tile{ CoordsXY{ s.position.x, s.position.y } };
            return std::find(doors.begin(), doors.end(), tile) != doors.end();
        };
        size_t i = 0;
        while (i < trace.size())
        {
            if (trace[i].visible())
            {
                i++;
                continue;
            }
            const size_t start = i;
            while (i < trace.size() && !trace[i].visible())
            {
                if (!mayHide(trace[i].state))
                    found.push_back("hidden in a foreign state at tick " + std::to_string(trace[i].tick));
                i++;
            }
            if (start > 0 && !atDoor(trace[start - 1]))
                found.push_back("vanished off the door at tick " + std::to_string(trace[start].tick));
            if (i == trace.size())
                break;
            if (!atDoor(trace[i]))
                found.push_back("reappeared off the door at tick " + std::to_string(trace[i].tick));
            if (trace[i].tick - trace[start].tick < minHiddenTicks)
                found.push_back("flickered at tick " + std::to_string(trace[start].tick));
        }
        return found;
    }

    // A guest's hidden spans at a walk-in ride (D-3006, D-3403): hidden only while entering, on or leaving `ride`, for at
    // least `minHiddenTicks`, vanishing from one of `entries` and back in view on one of `exits`. A span still open at
    // the end of the trace is only checked at its start.
    inline std::vector<std::string> GuestHiddenSpanFaults(
        const PeepTrace& trace, RideId ride, const std::vector<TileCoordsXY>& entries, const std::vector<TileCoordsXY>& exits,
        uint32_t minHiddenTicks)
    {
        std::vector<std::string> found;
        const auto on = [](const PeepSample& s, const std::vector<TileCoordsXY>& tiles) {
            const TileCoordsXY tile{ CoordsXY{ s.position.x, s.position.y } };
            return std::find(tiles.begin(), tiles.end(), tile) != tiles.end();
        };
        const auto riding = [ride](const PeepSample& s) {
            return s.ride == ride
                && (s.state == PeepState::enteringRide || s.state == PeepState::onRide || s.state == PeepState::leavingRide);
        };
        size_t i = 0;
        while (i < trace.size())
        {
            if (trace[i].visible())
            {
                i++;
                continue;
            }
            const size_t start = i;
            for (; i < trace.size() && !trace[i].visible(); i++)
            {
                if (!riding(trace[i]))
                    found.push_back("hidden off the ride at tick " + std::to_string(trace[i].tick));
            }
            if (start > 0 && !on(trace[start - 1], entries))
                found.push_back("vanished off the building at tick " + std::to_string(trace[start].tick));
            if (i == trace.size())
                break;
            if (!on(trace[i], exits))
                found.push_back("reappeared off the exit at tick " + std::to_string(trace[i].tick));
            if (trace[i].tick - trace[start].tick < minHiddenTicks)
                found.push_back("flickered at tick " + std::to_string(trace[start].tick));
        }
        return found;
    }
} // namespace OpenRCT2::Zoo
