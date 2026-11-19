/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EncounterHost.h"

#include "EncounterQueue.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        KioskRecord* Find(EncounterState& state, const KioskKey& key)
        {
            const auto it = std::find_if(
                state.kiosks.begin(), state.kiosks.end(), [&key](const KioskRecord& record) { return record.key == key; });
            return it == state.kiosks.end() ? nullptr : &*it;
        }
    } // namespace

    bool IsStintFull(const KioskRecord& record)
    {
        return record.stint >= kMaxSessionsPerStint;
    }

    bool IsResting(const KioskRecord& record, uint16_t nowStamp)
    {
        // Unsigned 16-bit subtraction keeps the elapsed count right across the stamp's wrap.
        const auto sinceRelease = static_cast<uint16_t>(nowStamp - record.phaseTicks);
        return record.host.IsNull() && IsStintFull(record) && sinceRelease < kStintRestTicks;
    }

    bool IsAwaitingHost(const KioskRecord& record, uint16_t nowStamp)
    {
        return !record.queue.empty() && record.phase == EncounterPhase::idle && !IsResting(record, nowStamp);
    }

    const KioskRecord* FindHostedRecord(const EncounterState& state, EntityId keeper)
    {
        const auto it = std::find_if(
            state.kiosks.begin(), state.kiosks.end(), [keeper](const KioskRecord& record) { return record.host == keeper; });
        return it == state.kiosks.end() ? nullptr : &*it;
    }

    EncounterState WithHost(EncounterState state, const KioskKey& key, EntityId keeper)
    {
        if (auto* record = Find(state, key); record != nullptr)
        {
            record->host = keeper;
            record->stint = 0;
            if (record->phase == EncounterPhase::idle)
                record->phaseTicks = 0;
        }
        return state;
    }

    EncounterState WithSessionCounted(EncounterState state, const KioskKey& key)
    {
        if (auto* record = Find(state, key); record != nullptr && !IsStintFull(*record))
            record->stint++;
        return state;
    }

    EncounterState WithHostReleased(EncounterState state, const KioskKey& key, uint16_t nowStamp)
    {
        auto* record = Find(state, key);
        if (record == nullptr)
            return state;
        record->host = EntityId::GetNull();
        if (!IsStintFull(*record))
            record->stint = 0;
        else if (record->phase == EncounterPhase::idle)
            record->phaseTicks = nowStamp;
        if (IsRecordEmpty(*record))
            state.kiosks.erase(state.kiosks.begin() + (record - state.kiosks.data()));
        return state;
    }
} // namespace OpenRCT2::Zoo
