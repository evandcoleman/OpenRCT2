/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdlib>
#include <functional>
#include <openrct2/entity/EntityBase.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/world/Location.hpp>
#include <string>
#include <vector>

namespace OpenRCT2::ZooTest
{
    /**
     * Per-tick trace of a staff member's walk into a pen and out, or of an animal led home (game-presentation rules:
     * no teleports, continuous visibility, the fence crossed only at the gate). Call observe() after every tick.
     */
    class StaffMotionTrace
    {
    public:
        static constexpr int32_t kMaxStepPerTick = 4; // world units; staff walk 1-2
        static constexpr int32_t kMaxRisePerTick = 2;
        static constexpr size_t kMaxViolations = 10;

        StaffMotionTrace(
            const EntityBase& entity, std::function<bool(const TileCoordsXY&)> inPen, TileCoordsXY gateInside,
            TileCoordsXY gatePath)
            : _entity(entity)
            , _inPen(std::move(inPen))
            , _gateInside(gateInside)
            , _gatePath(gatePath)
            , _previous(entity.getLocation())
        {
        }

        void observe(uint32_t tick)
        {
            const auto now = _entity.getLocation();
            if (now.x == kLocationNull)
            {
                note("hidden at tick " + std::to_string(tick));
                return;
            }
            const auto step = std::abs(now.x - _previous.x) + std::abs(now.y - _previous.y);
            if (step > kMaxStepPerTick)
                note("moved " + std::to_string(step) + " at tick " + std::to_string(tick));
            _lastStep = step;
            if (std::abs(now.z - _previous.z) > kMaxRisePerTick)
                note("rose " + std::to_string(now.z - _previous.z) + " at tick " + std::to_string(tick));
            const TileCoordsXY from{ CoordsXY{ _previous } };
            const TileCoordsXY to{ CoordsXY{ now } };
            const bool throughGate = (from == _gateInside && to == _gatePath) || (from == _gatePath && to == _gateInside);
            if (_inPen(from) != _inPen(to) && !throughGate)
                note("crossed the fence away from the gate at tick " + std::to_string(tick));
            _wentIn = _wentIn || _inPen(to);
            _inPenNow = _inPen(to);
            _previous = now;
        }

        [[nodiscard]] const std::vector<std::string>& violations() const
        {
            return _violations;
        }
        [[nodiscard]] std::string firstViolation() const
        {
            return _violations.empty() ? std::string{} : _violations.front();
        }
        // World units moved on the last observed tick.
        [[nodiscard]] int32_t lastStep() const
        {
            return _lastStep;
        }
        [[nodiscard]] bool wentIn() const
        {
            return _wentIn;
        }
        [[nodiscard]] bool inPen() const
        {
            return _inPenNow;
        }

    private:
        void note(const std::string& what)
        {
            if (_violations.size() < kMaxViolations)
                _violations.push_back(what);
        }

        const EntityBase& _entity;
        std::function<bool(const TileCoordsXY&)> _inPen;
        TileCoordsXY _gateInside;
        TileCoordsXY _gatePath;
        CoordsXYZ _previous;
        std::vector<std::string> _violations;
        bool _wentIn{};
        bool _inPenNow{};
        int32_t _lastStep{};
    };
} // namespace OpenRCT2::ZooTest
