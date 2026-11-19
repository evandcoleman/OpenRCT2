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
#include "EncounterKiosk.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    // Where a kiosk is in its session (M23, D-3331). Saved as its underlying byte; an unknown value refuses the file.
    enum class EncounterPhase : uint8_t
    {
        idle,             // no session running; a keeper may be waiting at the kiosk, the queue may be empty
        waitingForAnimal, // the front guest and the host are there; the serving animal is on its way (D-3311)
        inSession,        // the animal has arrived and the session clock runs
        count,
    };

    // The guests queued at one kiosk: the path tile has four slots (D-3305).
    constexpr size_t kMaxKioskQueue = 4;
    // More kiosk records than this refuses the file; a kiosk is a hatch on a pen's fence ring.
    constexpr size_t kMaxKioskRecords = 4096;

    /**
     * What one encounter kiosk is doing. Keyed by its hatch (the derived EncounterKiosk::key), kept sorted by key.
     * The kiosk itself is derived from the map and never saved; this is only the work in flight at it. Later steps
     * (9-11) drive it. Null ids mean nobody.
     */
    struct KioskRecord
    {
        KioskKey key;
        // Guests in slot order, front first. The order is the queue, so it is never sorted.
        std::vector<EntityId> queue;
        EncounterPhase phase{ EncounterPhase::idle };
        uint16_t phaseTicks{};
        // The keeper hosting here.
        EntityId host{ EntityId::GetNull() };
        // The animal serving the front guest.
        EntityId animal{ EntityId::GetNull() };
        // Sessions the current host has run at this kiosk in its stint.
        uint8_t stint{};

        bool operator==(const KioskRecord&) const = default;
    };

    // Encounters over the whole game.
    struct EncounterTotals
    {
        uint32_t sold{};      // sessions that ended with the guest served
        uint32_t hostTicks{}; // ticks a keeper spent hosting

        bool operator==(const EncounterTotals&) const = default;
    };

    /**
     * All encounter runtime state, saved from zoo chunk schema 11 (D-3331). The per-animal fields
     * (Animal::encountersToday, Animal::stress) live on the animals and are written as their own records.
     * Out of the desync snapshot (D-2706).
     */
    struct EncounterState
    {
        // Sorted by key, one per kiosk with work in flight or a keeper waiting.
        std::vector<KioskRecord> kiosks;
        // Guests who have had an encounter this visit, sorted by id.
        std::vector<EntityId> servedGuests;
        EncounterTotals totals;

        bool operator==(const EncounterState&) const = default;
    };

    // One animal's encounter fields (Animal::encountersToday, Animal::stress). The chunk holds non-zero rows only,
    // sorted by id.
    struct AnimalEncounterRecord
    {
        EntityId animal{ EntityId::GetNull() };
        uint8_t encountersToday{};
        uint8_t stress{};

        bool operator==(const AnimalEncounterRecord&) const = default;
    };

    /**
     * Refuses animal records a load found: more than kMaxAnimalsInPark, or not sorted by id with no repeats.
     * Throws std::runtime_error.
     */
    void ValidateAnimalEncounterRecords(const std::vector<AnimalEncounterRecord>& records);

    /**
     * Refuses data a load found: unsorted or duplicate kiosks, a queue longer than kMaxKioskQueue, an unknown phase
     * or edge, too many kiosks, an unsorted or duplicate served set. Throws std::runtime_error.
     */
    void ValidateEncounterState(const EncounterState& state);

    /**
     * Brings loaded state back in line with the entities (D-2104 style): queued guests who have left, or are queued
     * twice, drop out; a host that is not a living keeper or a serving animal that no longer exists is released in
     * place; a session that has lost its host, animal or front guest falls back to idle with its clock cleared; served
     * guests who have left are forgotten. Kiosks left with nothing to do are dropped.
     */
    [[nodiscard]] EncounterState SanitiseEncounterState(EncounterState state, GameState_t& gameState);
} // namespace OpenRCT2::Zoo
