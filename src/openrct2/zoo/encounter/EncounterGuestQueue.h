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
#include "../../world/Location.hpp"
#include "../ZooIdentifiers.h"
#include "../enclosure/EnclosureDetector.h"
#include "EncounterKiosk.h"

#include <optional>
#include <span>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct Guest;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    struct ZooState;

    /**
     * The guest side of an encounter kiosk's queue (M23, D-3306, D-3307, D-3308). A willing guest whose view across a
     * kiosk's edge ends joins the kiosk's line and keeps standing there (PeepState::watching with kSeatFlagEncounter);
     * the line's order is ZooState::encounters, and everything about where a guest stands follows from its slot. No
     * ScenarioRand, no entity data beyond the guest's own `currentSeat`, `var37` and `timeInQueue`.
     */

    // A kiosk found from the footpath tile in front of it.
    struct KioskAt
    {
        EnclosureId enclosure;
        const EncounterKiosk* kiosk{};
    };

    // The kiosk whose guests queue on `pathTile` and look across `viewEdge`, if the pen has one.
    [[nodiscard]] std::optional<KioskAt> FindKioskAt(const ZooState& zoo, const TileCoordsXYZ& pathTile, Direction viewEdge);

    // The kiosk with this key, if the pen still has it (a hatch removed or a pen broken means it does not).
    [[nodiscard]] const EncounterKiosk* FindKiosk(const ZooState& zoo, const KioskKey& key);

    /**
     * Where a guest heads to see pen `pen` (D-3306): when the pen has an open kiosk with room in its queue and the
     * guest is willing to buy, the kiosk edges among `spots`; nothing otherwise, and the caller keeps its own spots.
     * Draws no ScenarioRand.
     */
    [[nodiscard]] std::vector<ViewEdge> KioskGoalEdges(
        const GameState_t& gameState, const Guest& guest, EnclosureId pen, std::span<const ViewEdge> spots);

    // Willing to buy at `price` now (D-3306): not yet served this visit, cash covers it (any cash in a park without
    // money) and satisfaction x 3 does too. No randomness.
    [[nodiscard]] bool IsGuestWilling(const GameState_t& gameState, const Guest& guest, money64 price);

    // The view edge (from the path tile, towards the pen) a kiosk's queue looks across.
    [[nodiscard]] Direction QueueViewEdge(const KioskKey& key);

    /**
     * Joins `guest`, which has just finished viewing across `guest.var37 & 3` of the path tile `guest.nextLoc`, to the
     * kiosk's queue there when the kiosk is open, the guest is willing and there is room. The guest keeps its place
     * and is sent to its slot on foot. True when it joined.
     */
    [[nodiscard]] bool TryQueueGuest(GameState_t& gameState, Guest& guest);

    // Whether `guest` still waits in a kiosk's queue.
    [[nodiscard]] bool IsGuestHeld(const GameState_t& gameState, const Guest& guest);

    /**
     * The release primitive (D-3307): takes the guest out of its queue where it stands, with no refund, no effect and
     * no move. A guest that was walking to its slot stops. The guests behind move up on the next TickGuestQueues. A
     * guest that is not queued is left alone. Step 11's teardown (a hatch removed, a pen broken, a keeper or animal
     * gone) calls this for every guest it holds.
     */
    void ReleaseGuestInPlace(GameState_t& gameState, EntityId guest);

    // ReleaseGuestInPlace for everyone queued at the kiosk.
    void ReleaseKioskQueue(GameState_t& gameState, const KioskKey& key);

    /**
     * The per-tick pass over every queue, in kiosk key order: counts each guest's wait in `Guest::timeInQueue` and
     * releases whoever timed out (but never the front guest of a running session), whoever is no longer standing in
     * the queue (removed, picked up, leaving the park) and everyone at a kiosk whose hatch is gone; then walks each
     * remaining guest to its slot.
     */
    void TickGuestQueues(GameState_t& gameState);
} // namespace OpenRCT2::Zoo
