/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EncounterQueue.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // The record with `key`, or the place it would be inserted.
        std::vector<KioskRecord>::const_iterator LowerBound(const EncounterState& state, const KioskKey& key)
        {
            return std::lower_bound(
                state.kiosks.begin(), state.kiosks.end(), key, [](const KioskRecord& record, const KioskKey& k) {
                    return record.key < k;
                });
        }

        // A record with nobody queued, no host and no session left to run is nothing; it is not kept (D-3332).
        bool IsEmpty(const KioskRecord& record)
        {
            return record.queue.empty() && record.host.IsNull() && record.phase == EncounterPhase::idle;
        }
    } // namespace

    bool HasQueueTimedOut(uint16_t ticksWaited)
    {
        return ticksWaited >= kQueueTimeoutTicks;
    }

    const KioskRecord* FindRecord(const EncounterState& state, const KioskKey& key)
    {
        const auto it = LowerBound(state, key);
        return it != state.kiosks.end() && it->key == key ? &*it : nullptr;
    }

    std::optional<QueuePlace> PlaceOf(const EncounterState& state, EntityId guest)
    {
        for (const auto& record : state.kiosks)
        {
            const auto it = std::find(record.queue.begin(), record.queue.end(), guest);
            if (it != record.queue.end())
                return QueuePlace{ record.key, static_cast<size_t>(it - record.queue.begin()) };
        }
        return std::nullopt;
    }

    bool IsQueued(const EncounterState& state, EntityId guest)
    {
        return PlaceOf(state, guest).has_value();
    }

    bool HasQueueRoom(const EncounterState& state, const KioskKey& key)
    {
        const auto* record = FindRecord(state, key);
        return record == nullptr || record->queue.size() < kMaxKioskQueue;
    }

    EncounterState WithGuestQueued(EncounterState state, const KioskKey& key, EntityId guest)
    {
        if (!HasQueueRoom(state, key) || IsQueued(state, guest))
            return state;
        auto it = state.kiosks.begin() + (LowerBound(state, key) - state.kiosks.begin());
        if (it == state.kiosks.end() || !(it->key == key))
            it = state.kiosks.insert(it, KioskRecord{ .key = key });
        it->queue.push_back(guest);
        return state;
    }

    EncounterState WithoutGuest(EncounterState state, EntityId guest)
    {
        for (auto it = state.kiosks.begin(); it != state.kiosks.end(); ++it)
        {
            const auto at = std::find(it->queue.begin(), it->queue.end(), guest);
            if (at == it->queue.end())
                continue;
            it->queue.erase(at);
            if (IsEmpty(*it))
                state.kiosks.erase(it);
            return state;
        }
        return state;
    }

    uint8_t QueueSlotVar37(Direction viewEdge, size_t slot)
    {
        const auto position = static_cast<uint8_t>(std::min(slot, kMaxKioskQueue - 1));
        return static_cast<uint8_t>(viewEdge | (position << 2));
    }
} // namespace OpenRCT2::Zoo
