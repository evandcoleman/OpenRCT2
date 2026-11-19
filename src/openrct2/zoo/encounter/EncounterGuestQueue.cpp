/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EncounterGuestQueue.h"

#include "../../GameState.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Guest.h"
#include "../../peep/GuestViewing.h"
#include "../../util/Util.h"
#include "../../world/Park.h"
#include "../ZooState.h"
#include "EncounterQueue.h"
#include "EncounterRules.h"

#include <algorithm>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // How close to its spot a guest has to be to have arrived (the watching destination tolerance).
        constexpr int32_t kSlotTolerance = 3;

        bool IsServed(const ZooState& zoo, EntityId guest)
        {
            return std::binary_search(zoo.encounters.servedGuests.begin(), zoo.encounters.servedGuests.end(), guest);
        }

        // Still standing in the queue as the queue left it: watching, flagged, and not on its way out of the park.
        bool IsStandingInQueue(const Guest* guest)
        {
            return guest != nullptr && guest->state == PeepState::watching && (guest->currentSeat & kSeatFlagEncounter) != 0
                && !guest->peepFlags.has(PeepFlag::leavingPark);
        }

        // Frees the guest where it stands: no longer flagged, and a stand timer that runs out at once, so it walks
        // off from here. A guest still on its way to a slot stops (it is made to have arrived).
        void FreeGuest(Guest& guest)
        {
            guest.currentSeat &= ~kSeatFlagEncounter;
            guest.timeInQueue = 0;
            if (guest.state != PeepState::watching)
                return;
            guest.subState = 1;
            guest.timeToStand = 1;
            guest.setDestination(guest.getLocation(), kSlotTolerance);
        }

        // Sends the guest to line slot `slot`: it keeps its place and walks the short way across its path tile. A
        // guest already on its slot's watching position is left alone.
        void AimAtSlot(Guest& guest, const EncounterKiosk& kiosk, size_t slot)
        {
            const auto var37 = QueueSlotVar37(QueueViewEdge(kiosk.key), slot);
            if (guest.var37 == var37)
                return;
            guest.var37 = var37;
            guest.subState = 0; // Guest::updateWatching walks to the destination, then stands facing the edge
            if (guest.isActionIdle())
            {
                guest.action = PeepActionType::walking;
                guest.updateCurrentAnimationType();
            }
            const auto corner = kiosk.pathTile.toCoordsXYZ();
            guest.setDestination(CoordsXY{ corner.x, corner.y } + kWatchingPositionOffsets[var37 & 0x1F], kSlotTolerance);
        }
    } // namespace

    Direction QueueViewEdge(const KioskKey& key)
    {
        return DirectionReverse(key.edge);
    }

    const EncounterKiosk* FindKiosk(const ZooState& zoo, const KioskKey& key)
    {
        for (const auto& habitat : zoo.habitats)
        {
            const auto it = std::find_if(
                habitat.kiosks.begin(), habitat.kiosks.end(), [&key](const EncounterKiosk& kiosk) { return kiosk.key == key; });
            if (it != habitat.kiosks.end())
                return &*it;
        }
        return nullptr;
    }

    std::optional<KioskAt> FindKioskAt(const ZooState& zoo, const TileCoordsXYZ& pathTile, Direction viewEdge)
    {
        for (const auto& habitat : zoo.habitats)
        {
            const auto it = std::find_if(habitat.kiosks.begin(), habitat.kiosks.end(), [&](const EncounterKiosk& kiosk) {
                return kiosk.pathTile == pathTile && QueueViewEdge(kiosk.key) == viewEdge;
            });
            if (it != habitat.kiosks.end())
                return KioskAt{ habitat.id, &*it };
        }
        return std::nullopt;
    }

    bool IsGuestWilling(const GameState_t& gameState, const Guest& guest, money64 price)
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        // A park without money asks for none: the price is then covered by whatever the guest has.
        const auto cash = gameState.park.flags.has(ParkFlag::noMoney) ? price : guest.cashInPocket;
        const bool hadEncounter = zoo != nullptr && IsServed(*zoo, guest.id);
        return IsWilling({ cash, guest.happiness, hadEncounter }, price);
    }

    std::vector<ViewEdge> KioskGoalEdges(
        const GameState_t& gameState, const Guest& guest, EnclosureId pen, std::span<const ViewEdge> spots)
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        const auto* habitat = zoo == nullptr ? nullptr : zoo->findHabitat(pen);
        if (habitat == nullptr || habitat->kiosks.empty())
            return {};
        const auto offer = PenOffer(pen);
        if (!offer.has_value() || !IsGuestWilling(gameState, guest, offer->price))
            return {};
        std::vector<ViewEdge> edges;
        for (const auto& spot : spots)
        {
            const auto it = std::find_if(habitat->kiosks.begin(), habitat->kiosks.end(), [&spot](const EncounterKiosk& kiosk) {
                return kiosk.pathTile == spot.pathTile && QueueViewEdge(kiosk.key) == spot.edge;
            });
            if (it != habitat->kiosks.end() && HasQueueRoom(zoo->encounters, it->key))
                edges.push_back(spot);
        }
        return edges;
    }

    bool TryQueueGuest(GameState_t& gameState, Guest& guest)
    {
        auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr || guest.peepFlags.has(PeepFlag::leavingPark))
            return false;
        const auto at = FindKioskAt(*zoo, TileCoordsXYZ{ guest.nextLoc }, static_cast<Direction>(guest.var37 & 3));
        if (!at.has_value() || !HasQueueRoom(zoo->encounters, at->kiosk->key) || IsQueued(zoo->encounters, guest.id))
            return false;
        const auto offer = PenOffer(at->enclosure);
        if (!offer.has_value() || !IsGuestWilling(gameState, guest, offer->price))
            return false;

        zoo->encounters = WithGuestQueued(std::move(zoo->encounters), at->kiosk->key, guest.id);
        guest.currentSeat |= kSeatFlagEncounter;
        guest.timeInQueue = 0;
        AimAtSlot(guest, *at->kiosk, PlaceOf(zoo->encounters, guest.id)->slot);
        return true;
    }

    bool IsGuestHeld(const GameState_t& gameState, const Guest& guest)
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        return zoo != nullptr && IsQueued(zoo->encounters, guest.id);
    }

    void ReleaseGuestInPlace(GameState_t& gameState, EntityId guestId)
    {
        auto& zoo = GetZooState(gameState);
        if (!IsQueued(zoo.encounters, guestId))
            return;
        zoo.encounters = WithoutGuest(std::move(zoo.encounters), guestId);
        if (auto* guest = gameState.entities.getEntity<Guest>(guestId); guest != nullptr)
            FreeGuest(*guest);
    }

    void ReleaseKioskQueue(GameState_t& gameState, const KioskKey& key)
    {
        const auto* record = FindRecord(GetZooState(gameState).encounters, key);
        if (record == nullptr)
            return;
        const auto queued = record->queue; // each release edits the record
        for (const auto guest : queued)
            ReleaseGuestInPlace(gameState, guest);
    }

    void TickGuestQueues(GameState_t& gameState)
    {
        auto& zoo = GetZooState(gameState);
        if (zoo.encounters.kiosks.empty())
            return;

        // Who has to go: everyone at a kiosk with no hatch, anyone not standing in the queue any more and anyone out of
        // patience. The front guest of a running session is held by the session, not by its patience.
        std::vector<EntityId> leaving;
        for (const auto& record : zoo.encounters.kiosks)
        {
            const bool isGone = FindKiosk(zoo, record.key) == nullptr;
            for (size_t slot = 0; slot < record.queue.size(); slot++)
            {
                auto* guest = gameState.entities.getEntity<Guest>(record.queue[slot]);
                if (isGone || !IsStandingInQueue(guest))
                {
                    leaving.push_back(record.queue[slot]);
                    continue;
                }
                guest->timeInQueue = AddClamp<uint16_t>(guest->timeInQueue, 1);
                const bool isInSession = slot == 0 && record.phase != EncounterPhase::idle;
                if (!isInSession && HasQueueTimedOut(guest->timeInQueue))
                    leaving.push_back(record.queue[slot]);
            }
        }
        for (const auto guest : leaving)
            ReleaseGuestInPlace(gameState, guest);

        // Those who stay move up to their slots.
        for (const auto& record : zoo.encounters.kiosks)
        {
            const auto* kiosk = FindKiosk(zoo, record.key);
            for (size_t slot = 0; slot < record.queue.size() && kiosk != nullptr; slot++)
            {
                if (auto* guest = gameState.entities.getEntity<Guest>(record.queue[slot]); guest != nullptr)
                    AimAtSlot(*guest, *kiosk, slot);
            }
        }
    }
} // namespace OpenRCT2::Zoo
