/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../Identifiers.h"
#include "EncounterState.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace OpenRCT2::Zoo
{
    /**
     * The guest queue at an encounter kiosk (M23, D-3307): pure logic over EncounterState, so it needs no map, guest
     * or clock. Every function takes the state by value and returns the next one (nothing is mutated), and none draws
     * randomness.
     */

    // A queued guest gives up after this many ticks (D-3307). The wait is counted by the caller, one tick at a time.
    constexpr uint16_t kQueueTimeoutTicks = 2048;

    [[nodiscard]] bool HasQueueTimedOut(uint16_t ticksWaited);

    // The kiosk's record, or nothing when it has none (nobody queued, nobody hosting).
    [[nodiscard]] const KioskRecord* FindRecord(const EncounterState& state, const KioskKey& key);

    // Where `guest` waits: the kiosk and its place in the line (0 is the front), or nothing when it is in no queue.
    struct QueuePlace
    {
        KioskKey kiosk;
        size_t slot{};

        bool operator==(const QueuePlace&) const = default;
    };
    [[nodiscard]] std::optional<QueuePlace> PlaceOf(const EncounterState& state, EntityId guest);

    // A record with nobody queued, no host and no session left to run is nothing; it is not kept (D-3332).
    [[nodiscard]] bool IsRecordEmpty(const KioskRecord& record);

    [[nodiscard]] bool IsQueued(const EncounterState& state, EntityId guest);

    // Whether the kiosk's line has a free slot (kMaxKioskQueue in all).
    [[nodiscard]] bool HasQueueRoom(const EncounterState& state, const KioskKey& key);

    /**
     * `guest` at the back of the kiosk's line, creating the kiosk's record in key order when it has none. Unchanged
     * when the line is full or the guest already waits anywhere (a guest is in one line at a time).
     */
    [[nodiscard]] EncounterState WithGuestQueued(EncounterState state, const KioskKey& key, EntityId guest);

    /**
     * `guest` out of whatever line it is in: those behind it move up a slot. A kiosk left with nobody queued, no host
     * and no session running loses its record, as a load's sanitise pass does (D-3332). Unchanged when it was queued
     * nowhere.
     */
    [[nodiscard]] EncounterState WithoutGuest(EncounterState state, EntityId guest);

    /**
     * The watching position (`var37`, edge | position << 2) of line slot `slot` for a guest looking across
     * `viewEdge` of the kiosk's path tile. The four slots are the four watching positions of that edge, front first.
     */
    [[nodiscard]] uint8_t QueueSlotVar37(Direction viewEdge, size_t slot);
} // namespace OpenRCT2::Zoo
