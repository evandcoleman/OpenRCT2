/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "AnimalMotionTrace.h"

#include <openrct2/zoo/entity/FlightPath.h>
#include <optional>

namespace OpenRCT2::ZooTest
{
    // M21c (game-presentation rules): the absolute checks on a flier, each against ground truth rather than against the
    // previous tick. One sample per tick; the recorder fills what it knows from the sim and the map.
    struct FlightSample
    {
        AnimalMotionSample motion;
        std::optional<int32_t> planZ; // FlightPosition(plan, step).z, set while state == flying
        int32_t limitZ{};             // the most height the leg may reach: its ceiling, or a perch that stands higher
        int32_t groundZ{};            // WalkingZ under the animal
        std::optional<int32_t> perchTop; // the top of the perch on the tile that contains x, y, if any
    };

    using FlightTrace = std::vector<FlightSample>;

    // While flying: the fly animation, z exactly on the plan, never above the ceiling. Otherwise: not the fly
    // animation, and z exactly on the ground or on the top of the perch on that tile (a landed bird sits on one or the
    // other, never between).
    inline std::vector<std::string> FlightViolations(const FlightTrace& trace)
    {
        std::vector<std::string> violations;
        for (const auto& s : trace)
        {
            const auto tick = std::to_string(s.motion.tick);
            const auto z = s.motion.position.z;
            if (s.motion.state == Zoo::AnimalState::flying)
            {
                if (s.motion.anim != Zoo::AnimalAnimation::fly)
                    violations.push_back("flying without the fly animation at tick " + tick);
                if (!s.planZ.has_value() || z != *s.planZ)
                    violations.push_back("z " + std::to_string(z) + " is off the flight plan at tick " + tick);
                if (z > s.limitZ)
                    violations.push_back("above the ceiling at tick " + tick);
                continue;
            }
            if (s.motion.anim == Zoo::AnimalAnimation::fly)
                violations.push_back("fly animation while not flying at tick " + tick);
            const bool onGround = z == s.groundZ;
            const bool onPerch = s.perchTop.has_value() && z == *s.perchTop;
            if (!onGround && !onPerch)
                violations.push_back("z " + std::to_string(z) + " is neither the ground nor a perch top at tick " + tick);
        }
        return violations;
    }
} // namespace OpenRCT2::ZooTest
