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

namespace OpenRCT2::ZooTest
{
    // M21 (game-presentation rules): the permanent invariants every trace of an animal that swims or flies must pass.
    // Written first against a synthetic teleport trace (ZooMotionInvariants in ZooSwimTests.cpp), then applied to the
    // swim and flight fixtures.

    // The most an animal may change height in one tick: a bird climbing to a perch. A walker or swimmer changes height
    // by none on level ground.
    constexpr int32_t kMaxZStepPerTick = 8;

    struct MotionBounds
    {
        int32_t maxStepXY{}; // |dx| + |dy| a tick: the species' fastest gait, two axes for a flier
        int32_t maxStepZ{ kMaxZStepPerTick };
    };

    // Visible every tick, within the gait, within the climb.
    inline std::vector<std::string> MotionViolations(const AnimalMotionTrace& trace, const MotionBounds& bounds)
    {
        std::vector<std::string> violations;
        for (size_t i = 0; i < trace.size(); i++)
        {
            const auto tick = std::to_string(trace[i].tick);
            if (!trace[i].visible)
                violations.push_back("hidden at tick " + tick);
            if (i == 0)
                continue;
            const auto step = StepBetween(trace[i - 1], trace[i]);
            if (step > bounds.maxStepXY)
                violations.push_back("moved " + std::to_string(step) + " units at tick " + tick);
            const auto rise = std::abs(trace[i].position.z - trace[i - 1].position.z);
            if (rise > bounds.maxStepZ)
                violations.push_back("changed height by " + std::to_string(rise) + " at tick " + tick);
        }
        return violations;
    }

    // M26 B4: z follows the water. On a flooded tile the animal rides the surface of the water, never the bed under it,
    // and on land it stands on the ground, so `surfaceZ` (the ground, or the water's surface where flooded) is the one
    // truth for every sample.
    inline std::vector<std::string> WaterSurfaceViolations(
        const AnimalMotionTrace& trace, const std::function<int32_t(const AnimalMotionSample&)>& surfaceZ)
    {
        std::vector<std::string> violations;
        for (const auto& sample : trace)
        {
            const auto expected = surfaceZ(sample);
            if (sample.position.z != expected)
                violations.push_back(
                    "z " + std::to_string(sample.position.z) + " not the surface " + std::to_string(expected) + " at tick "
                    + std::to_string(sample.tick));
        }
        return violations;
    }

    // The swim animation shows exactly where the water is deep, and walk and swim only change at the water's edge:
    // never a swim frame on dry ground, never a land pose (walk, idle, eat) in the deep, where it would stand on the
    // water surface (M21b, D-3121), never a switch in mid-pool.
    inline std::vector<std::string> MediumViolations(
        const AnimalMotionTrace& trace, const std::function<bool(const AnimalMotionSample&)>& isDeep)
    {
        using Zoo::AnimalAnimation;
        std::vector<std::string> violations;
        for (size_t i = 0; i < trace.size(); i++)
        {
            const auto tick = std::to_string(trace[i].tick);
            const bool deep = isDeep(trace[i]);
            if (trace[i].anim == AnimalAnimation::swim && !deep)
                violations.push_back("swimming on dry ground at tick " + tick);
            if (trace[i].anim != AnimalAnimation::swim && deep)
                violations.push_back("standing on deep water at tick " + tick);
            if (i == 0)
                continue;
            const auto before = trace[i - 1].anim;
            const bool locomotion = (before == AnimalAnimation::walk || before == AnimalAnimation::swim)
                && (trace[i].anim == AnimalAnimation::walk || trace[i].anim == AnimalAnimation::swim);
            if (locomotion && before != trace[i].anim && isDeep(trace[i - 1]) == deep)
                violations.push_back("changed between walk and swim away from the water's edge at tick " + tick);
        }
        return violations;
    }
} // namespace OpenRCT2::ZooTest
