/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EncounterState.h"

#include "../../GameState.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Guest.h"
#include "../../entity/Staff.h"
#include "../entity/Animal.h"
#include "../guest/GuestViewHistory.h"
#include "../lifecycle/PopulationLimits.h"

#include <algorithm>
#include <stdexcept>

namespace OpenRCT2::Zoo
{
    namespace
    {
        [[noreturn]] void Refuse(const char* what)
        {
            throw std::runtime_error(std::string("Park file has corrupt zoo data: ") + what);
        }

        template<typename T, typename Less>
        bool IsStrictlyIncreasing(const std::vector<T>& list, Less less)
        {
            return std::adjacent_find(list.begin(), list.end(), [&less](const T& a, const T& b) { return !less(a, b); })
                == list.end();
        }

        bool IsLivingKeeper(GameState_t& gameState, EntityId id)
        {
            const auto* staff = gameState.entities.getEntity<Staff>(id);
            return staff != nullptr && staff->assignedStaffType == StaffType::zookeeper;
        }

        // What a kiosk may hold, given who is still there: queued guests who left (or queue twice) drop out, stale
        // host and animal ids clear, and a session without its parts falls back to idle.
        KioskRecord ReleaseOrphans(KioskRecord kiosk, GameState_t& gameState, std::vector<EntityId>& queuedElsewhere)
        {
            std::vector<EntityId> queue;
            for (const auto guest : kiosk.queue)
            {
                if (gameState.entities.getEntity<Guest>(guest) == nullptr)
                    continue;
                if (std::find(queuedElsewhere.begin(), queuedElsewhere.end(), guest) != queuedElsewhere.end())
                    continue;
                queuedElsewhere.push_back(guest);
                queue.push_back(guest);
            }
            kiosk.queue = std::move(queue);
            if (!IsLivingKeeper(gameState, kiosk.host))
                kiosk.host = EntityId::GetNull();
            if (gameState.entities.getEntity<Animal>(kiosk.animal) == nullptr)
                kiosk.animal = EntityId::GetNull();

            const bool hasSession = kiosk.phase != EncounterPhase::idle;
            const bool sessionIntact = !kiosk.host.IsNull() && !kiosk.queue.empty()
                && (kiosk.phase != EncounterPhase::inSession || !kiosk.animal.IsNull());
            if (!hasSession || !sessionIntact)
            {
                kiosk.phase = EncounterPhase::idle;
                kiosk.phaseTicks = 0;
                kiosk.animal = EntityId::GetNull();
            }
            return kiosk;
        }
    } // namespace

    void ValidateAnimalEncounterRecords(const std::vector<AnimalEncounterRecord>& records)
    {
        if (records.size() > kMaxAnimalsInPark)
            Refuse("more encounter animal records than animals allowed");
        if (!IsStrictlyIncreasing(
                records, [](const AnimalEncounterRecord& a, const AnimalEncounterRecord& b) { return a.animal < b.animal; }))
            Refuse("encounter animal records are not sorted by animal");
    }

    void ValidateEncounterState(const EncounterState& state)
    {
        if (state.kiosks.size() > kMaxKioskRecords)
            Refuse("too many encounter kiosks");
        if (!IsStrictlyIncreasing(
                state.kiosks, [](const KioskRecord& a, const KioskRecord& b) { return a.key < b.key; }))
            Refuse("encounter kiosks are not sorted by key");
        for (const auto& kiosk : state.kiosks)
        {
            if (kiosk.queue.size() > kMaxKioskQueue)
                Refuse("an encounter queue is longer than its slots");
            if (kiosk.phase >= EncounterPhase::count)
                Refuse("an encounter kiosk has an unknown phase");
            if (kiosk.key.edge >= kNumOrthogonalDirections)
                Refuse("an encounter kiosk is on an unknown edge");
        }
        if (state.servedGuests.size() > kMaxGuestRecords)
            Refuse("too many encounter guests served");
        if (!IsStrictlyIncreasing(state.servedGuests, [](EntityId a, EntityId b) { return a < b; }))
            Refuse("served encounter guests are not sorted");
    }

    EncounterState SanitiseEncounterState(EncounterState state, GameState_t& gameState)
    {
        EncounterState result;
        result.totals = state.totals;
        std::vector<EntityId> queued;
        for (auto& kiosk : state.kiosks)
        {
            auto released = ReleaseOrphans(std::move(kiosk), gameState, queued);
            const bool hasWork = !released.queue.empty() || !released.host.IsNull();
            if (hasWork)
                result.kiosks.push_back(std::move(released));
        }
        for (const auto guest : state.servedGuests)
        {
            if (gameState.entities.getEntity<Guest>(guest) != nullptr)
                result.servedGuests.push_back(guest);
        }
        return result;
    }
} // namespace OpenRCT2::Zoo
