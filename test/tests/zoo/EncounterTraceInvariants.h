/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M23a step 12 (game-presentation rules): the permanent invariants every per-tick trace of an encounter must pass. The
// checks were written first against synthetic teleport traces (ZooEncounterTraceInvariants.SyntheticTraces*), then
// applied to the full-session scenarios.
//
//   guest   moves at most kMaxGuestStepPerTick a tick; visible every tick while queued (and so while meeting); is
//           "standing" only on its slot's spot; changes between walking and standing only when it reaches a slot
//           (walking -> standing) or is sent to another one (standing -> walking, slot changed)
//   keeper  visible and moves at most kMaxKeeperStepPerTick a tick
//   animal  AnimalMotionTrace through MotionViolations

#include "AnimalMotionInvariants.h"
#include "ZooEncounterFixture.h"

#include <openrct2/zoo/encounter/EncounterGuestQueue.h>

namespace OpenRCT2::ZooTest
{
    // How close to its slot's spot a standing guest is (the watching destination tolerance, plus the step that reaches it).
    constexpr int32_t kSlotArriveTolerance = 3 + kMaxGuestStepPerTick;

    struct GuestSample
    {
        uint32_t tick{};
        CoordsXY position;
        bool visible{};
        bool queued{};   // in the kiosk's line
        bool meeting{};  // at the front of a running session
        bool standing{}; // watching, arrived (subState 1)
        uint8_t var37{}; // the watching position its slot maps to
        CoordsXY slotSpot; // where that position is
    };
    using GuestTrace = std::vector<GuestSample>;

    struct KeeperSample
    {
        uint32_t tick{};
        CoordsXY position;
        bool visible{};
    };
    using KeeperTrace = std::vector<KeeperSample>;

    inline int32_t StepOf(const CoordsXY& a, const CoordsXY& b)
    {
        return std::abs(b.x - a.x) + std::abs(b.y - a.y);
    }

    // Guest: visible, within its gait, and the walking/standing switch only at a slot.
    inline std::vector<std::string> GuestViolations(const GuestTrace& trace)
    {
        std::vector<std::string> violations;
        for (size_t i = 0; i < trace.size(); i++)
        {
            const auto& now = trace[i];
            const auto tick = std::to_string(now.tick);
            if (!now.visible)
            {
                if (now.queued || now.meeting)
                    violations.push_back("guest hidden while " + std::string(now.meeting ? "meeting" : "queued") + " at tick " + tick);
                continue;
            }
            if (now.queued && now.standing && StepOf(now.position, now.slotSpot) > kSlotArriveTolerance)
                violations.push_back("guest standing off its slot at tick " + tick);
            if (i == 0 || !trace[i - 1].visible)
                continue;
            const auto& before = trace[i - 1];
            const auto step = StepOf(before.position, now.position);
            if (step > kMaxGuestStepPerTick)
                violations.push_back("guest moved " + std::to_string(step) + " units at tick " + tick);
            if (!before.queued || !now.queued)
                continue;
            if (!before.standing && now.standing && StepOf(now.position, now.slotSpot) > kSlotArriveTolerance)
                violations.push_back("guest stopped walking away from its slot at tick " + tick);
            if (before.standing && !now.standing && before.var37 == now.var37)
                violations.push_back("guest set off walking with no new slot at tick " + tick);
        }
        return violations;
    }

    // Keeper: visible and moves continuously.
    inline std::vector<std::string> KeeperViolations(const KeeperTrace& trace)
    {
        std::vector<std::string> violations;
        for (size_t i = 0; i < trace.size(); i++)
        {
            const auto tick = std::to_string(trace[i].tick);
            if (!trace[i].visible)
                violations.push_back("keeper hidden at tick " + tick);
            if (i == 0 || !trace[i].visible || !trace[i - 1].visible)
                continue;
            const auto step = StepOf(trace[i - 1].position, trace[i].position);
            if (step > kMaxKeeperStepPerTick)
                violations.push_back("keeper moved " + std::to_string(step) + " units at tick " + tick);
        }
        return violations;
    }

    // Records the whole encounter scene one tick at a time: the guests the test follows, the keeper, and every animal
    // that has served (from the tick it was first sent), so its trace has no gaps between sessions.
    class EncounterTraceRecorder
    {
    public:
        EncounterTraceRecorder(GameState_t& gameState, Zoo::EncounterKiosk kiosk, std::vector<EntityId> guests, EntityId keeper)
            : _gameState(gameState)
            , _kiosk(std::move(kiosk))
            , _guestIds(std::move(guests))
            , _keeperId(keeper)
            , _guests(_guestIds.size())
        {
        }

        void record(uint32_t tick)
        {
            const auto& zoo = Zoo::GetZooState(_gameState);
            const auto* kioskRecord = Zoo::FindRecord(zoo.encounters, _kiosk.key);
            const auto inSession = kioskRecord != nullptr && kioskRecord->phase == Zoo::EncounterPhase::inSession;
            const auto corner = _kiosk.pathTile.toCoordsXY();
            for (size_t i = 0; i < _guestIds.size(); i++)
            {
                const auto* guest = _gameState.entities.tryGetEntity<Guest>(_guestIds[i]);
                if (guest == nullptr)
                    continue; // left the park: nothing to trace
                const auto queued = Zoo::IsQueued(zoo.encounters, guest->id);
                const auto isFront = kioskRecord != nullptr && !kioskRecord->queue.empty() && kioskRecord->queue.front() == guest->id;
                _guests[i].push_back({ tick, CoordsXY{ guest->x, guest->y }, guest->x != kLocationNull, queued,
                                       queued && inSession && isFront,
                                       guest->state == PeepState::watching && guest->subState == 1, guest->var37,
                                       corner + kWatchingPositionOffsets[guest->var37 & 0x1F] });
            }
            if (const auto* staff = _gameState.entities.tryGetEntity<Staff>(_keeperId); staff != nullptr)
                _keeper.push_back({ tick, CoordsXY{ staff->x, staff->y }, staff->x != kLocationNull });
            if (kioskRecord != nullptr && !kioskRecord->animal.IsNull() && !isTracked(kioskRecord->animal))
                _animals.push_back({ kioskRecord->animal, {} });
            for (auto& [id, trace] : _animals)
            {
                if (const auto* animal = _gameState.entities.tryGetEntity<Zoo::Animal>(id); animal != nullptr)
                    trace.push_back(SampleOf(tick, *animal));
            }
        }

        // Every invariant over every trace, named by who broke it.
        [[nodiscard]] std::vector<std::string> violations() const
        {
            std::vector<std::string> all;
            for (size_t i = 0; i < _guests.size(); i++)
            {
                for (auto& v : GuestViolations(_guests[i]))
                    all.push_back("guest " + std::to_string(i) + ": " + v);
            }
            for (auto& v : KeeperViolations(_keeper))
                all.push_back(v);
            for (const auto& [id, trace] : _animals)
            {
                for (auto& v : MotionViolations(trace, { kMaxAnimalStepPerTick }))
                    all.push_back("animal " + std::to_string(id.ToUnderlying()) + ": " + v);
            }
            return all;
        }

        [[nodiscard]] size_t animalsTraced() const
        {
            return _animals.size();
        }

        [[nodiscard]] const GuestTrace& guestTrace(size_t i) const
        {
            return _guests[i];
        }

    private:
        bool isTracked(EntityId id) const
        {
            return std::any_of(_animals.begin(), _animals.end(), [id](const auto& entry) { return entry.first == id; });
        }

        GameState_t& _gameState;
        Zoo::EncounterKiosk _kiosk;
        std::vector<EntityId> _guestIds;
        EntityId _keeperId;
        std::vector<GuestTrace> _guests;
        KeeperTrace _keeper;
        std::vector<std::pair<EntityId, AnimalMotionTrace>> _animals;
    };
} // namespace OpenRCT2::ZooTest
