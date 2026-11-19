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

#include <cstdint>

namespace OpenRCT2::Zoo
{
    /**
     * The keeper side of an encounter kiosk's state (M23, D-3309, D-3337): pure logic over EncounterState, so it needs
     * no map, keeper or clock. Every function takes the state by value and returns the next one, and none draws
     * randomness. `nowStamp` is the low 16 bits of the game tick count, which the rest period below is measured in.
     */

    // A host runs at most this many sessions in a stint (D-3309).
    constexpr uint8_t kMaxSessionsPerStint = 6;
    // After a full stint the kiosk rests this many ticks before any keeper may start a fresh one (D-3337): time for the
    // keeper to feed, refill and clean, which sit below hosting in the priority order.
    constexpr uint16_t kStintRestTicks = 256;

    [[nodiscard]] bool IsStintFull(const KioskRecord& record);

    /**
     * True while the record is hostless, its stint was full and it was released fewer than kStintRestTicks ago. The
     * rest began at the stamp left in `phaseTicks` (an idle kiosk has no session clock to keep there), and a stint that
     * is not full never rests.
     */
    [[nodiscard]] bool IsResting(const KioskRecord& record, uint16_t nowStamp);

    // A kiosk a keeper may take on: guests queued, no session running, not resting. Whether the current host (if any)
    // is still alive is the caller's question; this is only about the record.
    [[nodiscard]] bool IsAwaitingHost(const KioskRecord& record, uint16_t nowStamp);

    // The record `keeper` hosts, or nothing.
    [[nodiscard]] const KioskRecord* FindHostedRecord(const EncounterState& state, EntityId keeper);

    /**
     * `keeper` becomes the kiosk's host with a fresh stint (and, for an idle kiosk, a cleared stamp). Replaces whatever
     * host the record held, so a caller that found it dead may take over. Unchanged when the kiosk has no record.
     */
    [[nodiscard]] EncounterState WithHost(EncounterState state, const KioskKey& key, EntityId keeper);

    /**
     * One more session in the host's stint (saturating at kMaxSessionsPerStint). Step 11 calls this when a session
     * ends with the guest served or sent away. Unchanged when the kiosk has no record.
     */
    [[nodiscard]] EncounterState WithSessionCounted(EncounterState state, const KioskKey& key);

    /**
     * The kiosk loses its host. A full stint starts the rest (the stint stays full, the stamp is left in an idle
     * record's `phaseTicks`); any other stint ends, so the next host starts a fresh one. A record left with nobody
     * queued, no host and no session is dropped. Unchanged when the kiosk has no record.
     */
    [[nodiscard]] EncounterState WithHostReleased(EncounterState state, const KioskKey& key, uint16_t nowStamp);
} // namespace OpenRCT2::Zoo
