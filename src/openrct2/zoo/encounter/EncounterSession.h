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
#include "../../core/Money.hpp"
#include "EncounterGuestQueue.h"
#include "EncounterKiosk.h"

#include <cstdint>
#include <optional>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    /**
     * The encounter session (M23, D-3310, D-3311, D-3312, D-3338): what happens at a kiosk once a keeper hosts it and a
     * guest is at the head of its queue. One pass a tick, kiosks in key order, no ScenarioRand.
     *
     *   idle -> waitingForAnimal: the front guest stands in place, the host is ready (IsHostReady), the kiosk is open and
     *           the guest is still willing; the serving animal (PickServer among the offered species' animals) walks to
     *           the kiosk's spot by the drink route (AnimalState::goingToGuest).
     *   waitingForAnimal -> inSession: the animal has arrived (AnimalState::meeting). The guest pays the price (nothing in
     *           a park without money), the animal faces it and plays eat (feed) or idle (meet).
     *   inSession -> idle: after kSessionTicks the guest's happiness target rises, it thinks `animalEncounter`, joins the
     *           served set and walks off; the animal's day count and the totals go up; the host's stint counts one.
     *
     * Anything that takes a part away (hatch removed, pen broken, guest, animal or keeper gone or taken into care, the
     * kiosk closed) aborts the session: the front guest, the animal and the host are let go where they stand. Nobody is
     * refunded, and nothing is charged after the abort. A session that waits kAnimalWaitTicks without its animal is
     * abandoned the same way, unpaid.
     */

    constexpr uint16_t kSessionTicks = 384;
    constexpr uint16_t kAnimalWaitTicks = 1024;
    // How far a finished encounter lifts the guest's happiness target (D-3312).
    constexpr uint8_t kEncounterHappinessGain = 40;

    // The guest's target after an encounter: raised by kEncounterHappinessGain, clamped to the happiness range.
    [[nodiscard]] uint8_t HappinessAfterEncounter(uint8_t target);

    // A kiosk that is selling right now: its hatch is on a pen with an eligible animal of an encounter species.
    struct OpenKiosk
    {
        KioskAt at;
        KioskOffer offer;
    };
    [[nodiscard]] std::optional<OpenKiosk> FindOpenKiosk(const ZooState& zoo, const KioskKey& key);

    // Whether the pen has a hatch that is selling (the pen attraction's x110, D-3313).
    [[nodiscard]] bool HasOpenKiosk(const ZooState& zoo, EnclosureId pen);

    // One tick over every kiosk with work in flight. Runs after the animals and TickGuestQueues.
    void TickEncounterSessions(GameState_t& gameState);

    // Forgets served guests who have left the park (day start, next to the view history's prune, D-1505).
    void PruneServedGuests(GameState_t& gameState);
} // namespace OpenRCT2::Zoo
