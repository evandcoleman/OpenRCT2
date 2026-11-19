/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <openrct2/zoo/entity/Animal.h>
#include <string>
#include <vector>

namespace OpenRCT2::ZooTest
{
    // One tick of an animal's presentation state (game-presentation rules: motion bugs get a per-frame trace).
    struct AnimalMotionSample
    {
        uint32_t tick{};
        CoordsXYZ position;
        bool visible{};
        Zoo::AnimalState state{};
        Zoo::AnimalAnimation anim{};
        uint8_t frame{};
    };

    using AnimalMotionTrace = std::vector<AnimalMotionSample>;

    inline AnimalMotionSample SampleOf(uint32_t tick, const Zoo::Animal& animal)
    {
        return { tick, animal.getLocation(), animal.x != kLocationNull, animal.state, animal.anim, animal.frame };
    }

    inline int32_t StepBetween(const AnimalMotionSample& a, const AnimalMotionSample& b)
    {
        return std::abs(b.position.x - a.position.x) + std::abs(b.position.y - a.position.y);
    }

    // Game ground speed: tiles per game-second to world units per tick (32 units a tile, 40 ticks a second).
    constexpr double UnitsPerTick(double tilesPerSecond)
    {
        return tilesPerSecond * 32.0 / 40.0;
    }

    // Maximal runs [first, last] of consecutive samples that satisfy `inRun`.
    inline std::vector<std::pair<size_t, size_t>> RunsOf(
        const AnimalMotionTrace& trace, const std::function<bool(const AnimalMotionSample&)>& inRun)
    {
        std::vector<std::pair<size_t, size_t>> runs;
        for (size_t i = 0; i < trace.size(); i++)
        {
            if (!inRun(trace[i]))
                continue;
            if (!runs.empty() && runs.back().second + 1 == i)
                runs.back().second = i;
            else
                runs.push_back({ i, i });
        }
        return runs;
    }

    // World units covered over a run (from the sample before it).
    inline int32_t RunDistance(const AnimalMotionTrace& trace, std::pair<size_t, size_t> run)
    {
        int32_t distance = 0;
        for (size_t i = std::max<size_t>(run.first, 1); i <= run.second; i++)
            distance += StepBetween(trace[i - 1], trace[i]);
        return distance;
    }

    // Invariant (a): over every walking run in the gait, ground speed is within 10 % of the gait (plus two units for the
    // sub-unit remainder carried in and out). Runs too short to measure (under 16 units expected) are skipped.
    inline std::vector<std::string> GaitSpeedViolations(
        const AnimalMotionTrace& trace, const std::function<bool(const AnimalMotionSample&)>& inGait, double unitsPerTick,
        Zoo::AnimalAnimation gait = Zoo::AnimalAnimation::walk)
    {
        constexpr double kTolerance = 0.10;
        constexpr double kQuantisation = 2.0;
        constexpr double kMinMeasurable = 16.0;
        std::vector<std::string> violations;
        const auto runs = RunsOf(trace, [&inGait, gait](const AnimalMotionSample& s) { return inGait(s) && s.anim == gait; });
        for (const auto& run : runs)
        {
            const auto ticks = static_cast<double>(run.second - run.first + 1);
            const double expected = ticks * unitsPerTick;
            if (expected < kMinMeasurable)
                continue;
            const auto distance = RunDistance(trace, run);
            if (std::abs(distance - expected) > expected * kTolerance + kQuantisation)
                violations.push_back(
                    "ticks " + std::to_string(trace[run.first].tick) + "-" + std::to_string(trace[run.second].tick) + ": "
                    + std::to_string(distance) + " units, expected " + std::to_string(expected));
        }
        return violations;
    }

    // Invariant (b), foot slide: over every walk run, the walk frames shown match the distance covered at one frame per
    // stride / frames units, within a frame plus two units. A frame that advances while the animal stands, or ground
    // covered without the legs moving, breaks it.
    inline std::vector<std::string> FootSlideViolations(const AnimalMotionTrace& trace, uint8_t frames, double stride)
    {
        std::vector<std::string> violations;
        const double perFrame = stride / frames;
        const auto runs = RunsOf(trace, [](const AnimalMotionSample& s) { return s.anim == Zoo::AnimalAnimation::walk; });
        for (const auto& run : runs)
        {
            int32_t advanced = 0;
            for (size_t i = run.first + 1; i <= run.second; i++)
                advanced += (trace[i].frame - trace[i - 1].frame + frames) % frames;
            const auto distance = RunDistance(trace, run);
            if (std::abs(advanced * perFrame - distance) > perFrame + 2.0)
                violations.push_back(
                    "ticks " + std::to_string(trace[run.first].tick) + "-" + std::to_string(trace[run.second].tick) + ": "
                    + std::to_string(advanced) + " frames for " + std::to_string(distance) + " units (one frame per "
                    + std::to_string(perFrame) + ")");
        }
        return violations;
    }

    // How many distinct tiles the trace stands on (M17 review: a slow amble must still leave its tile).
    inline size_t TilesVisited(const AnimalMotionTrace& trace)
    {
        std::vector<TileCoordsXY> tiles;
        for (const auto& sample : trace)
        {
            const TileCoordsXY tile{ CoordsXY{ sample.position.x, sample.position.y } };
            if (std::find(tiles.begin(), tiles.end(), tile) == tiles.end())
                tiles.push_back(tile);
        }
        return tiles.size();
    }

    // Invariant (c), wander pacing, over the idle and roaming ticks after the first roam.
    struct WanderPacing
    {
        double movingShare{};         // roaming ticks over idle + roaming ticks
        int32_t longestHop{};         // units covered between pauses
        uint32_t shortestPause{};     // ticks of the shortest idle run between hops
        bool grazed{};                // idle with the eat animation (no food taken)
        bool stoodIdle{};             // idle with the idle animation
        uint32_t hops{};
    };

    inline WanderPacing PacingOf(const AnimalMotionTrace& trace)
    {
        using Zoo::AnimalState;
        WanderPacing pacing;
        pacing.shortestPause = UINT32_MAX;
        const auto firstRoam = std::find_if(
            trace.begin(), trace.end(), [](const AnimalMotionSample& s) { return s.state == AnimalState::roaming; });
        uint32_t roaming = 0;
        uint32_t idle = 0;
        uint32_t pause = 0;
        int32_t hop = 0;
        for (auto it = firstRoam; it != trace.end(); ++it)
        {
            const bool wasIdle = it != trace.begin() && std::prev(it)->state == AnimalState::idle;
            if (it->state == AnimalState::roaming)
            {
                if (wasIdle && pause > 0)
                {
                    pacing.shortestPause = std::min(pacing.shortestPause, pause);
                    pacing.hops++;
                }
                pause = 0;
                roaming++;
                if (it != trace.begin())
                    hop += StepBetween(*std::prev(it), *it);
                pacing.longestHop = std::max(pacing.longestHop, hop);
            }
            else if (it->state == AnimalState::idle)
            {
                hop = 0;
                pause++;
                idle++;
                pacing.grazed = pacing.grazed || it->anim == Zoo::AnimalAnimation::eat;
                pacing.stoodIdle = pacing.stoodIdle || it->anim == Zoo::AnimalAnimation::idle;
            }
        }
        if (pacing.shortestPause == UINT32_MAX)
            pacing.shortestPause = 0;
        pacing.movingShare = roaming + idle == 0 ? 0.0 : static_cast<double>(roaming) / (roaming + idle);
        return pacing;
    }

    // Invariant (d), no teleports: visible every tick, at most `maxStep` units a tick, level on flat ground.
    inline std::vector<std::string> TeleportViolations(const AnimalMotionTrace& trace, int32_t maxStep)
    {
        std::vector<std::string> violations;
        for (size_t i = 0; i < trace.size(); i++)
        {
            if (!trace[i].visible)
                violations.push_back("hidden at tick " + std::to_string(trace[i].tick));
            if (i == 0)
                continue;
            const auto step = StepBetween(trace[i - 1], trace[i]);
            if (step > maxStep)
                violations.push_back("moved " + std::to_string(step) + " at tick " + std::to_string(trace[i].tick));
            if (trace[i].position.z != trace[i - 1].position.z)
                violations.push_back("changed height at tick " + std::to_string(trace[i].tick));
        }
        return violations;
    }

    inline std::string FirstOf(const std::vector<std::string>& violations)
    {
        return violations.empty() ? std::string{} : violations.front() + " (+" + std::to_string(violations.size() - 1) + ")";
    }

    // The trace as CSV, for capture sheets (written only when the caller asks).
    inline void WriteTraceCsv(const AnimalMotionTrace& trace, const std::string& path)
    {
        std::ofstream out(path);
        out << "tick,x,y,z,visible,state,anim,frame\n";
        for (const auto& s : trace)
            out << s.tick << ',' << s.position.x << ',' << s.position.y << ',' << s.position.z << ',' << s.visible << ','
                << Zoo::AnimalStateName(s.state) << ',' << static_cast<int>(s.anim) << ',' << static_cast<int>(s.frame)
                << '\n';
    }
} // namespace OpenRCT2::ZooTest
