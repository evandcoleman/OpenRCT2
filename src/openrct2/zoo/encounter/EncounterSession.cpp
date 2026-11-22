/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EncounterSession.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../util/Util.h"
#include "../../entity/EntityList.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Guest.h"
#include "../../management/Finance.h"
#include "../../object/ObjectManager.h"
#include "../../peep/GuestViewing.h"
#include "../../world/Park.h"
#include "../ZooState.h"
#include "../entity/Animal.h"
#include "../object/AnimalObject.h"
#include "../staff/ZookeeperBehaviour.h"
#include "EncounterHost.h"
#include "EncounterQueue.h"
#include "EncounterRules.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Edits the kiosk's record in place of the state it is given; the state is returned for the caller to keep.
        template<typename Edit>
        EncounterState WithRecordEdited(EncounterState state, const KioskKey& key, Edit edit)
        {
            const auto it = std::find_if(
                state.kiosks.begin(), state.kiosks.end(), [&key](const KioskRecord& record) { return record.key == key; });
            if (it != state.kiosks.end())
                edit(*it);
            return state;
        }

        EncounterState WithPhase(EncounterState state, const KioskKey& key, EncounterPhase phase, EntityId animal)
        {
            return WithRecordEdited(std::move(state), key, [&](KioskRecord& record) {
                record.phase = phase;
                record.phaseTicks = 0;
                record.animal = animal;
            });
        }

        EncounterState WithSessionTicked(EncounterState state, const KioskKey& key)
        {
            return WithRecordEdited(std::move(state), key, [](KioskRecord& record) {
                record.phaseTicks = AddClamp<uint16_t>(record.phaseTicks, 1);
            });
        }

        EncounterState WithGuestServed(EncounterState state, EntityId guest)
        {
            const auto at = std::lower_bound(state.servedGuests.begin(), state.servedGuests.end(), guest);
            if (at == state.servedGuests.end() || *at != guest)
                state.servedGuests.insert(at, guest);
            return state;
        }

        EncounterState WithSale(EncounterState state)
        {
            state.totals.sold = AddClamp<uint32_t>(state.totals.sold, 1);
            return state;
        }

        EncounterState WithHostTick(EncounterState state)
        {
            state.totals.hostTicks = AddClamp<uint32_t>(state.totals.hostTicks, 1);
            return state;
        }

        // The guest at the head of the queue stands on its front slot and has stopped walking.
        bool IsInPlaceAtFront(const Guest* guest, const KioskKey& key)
        {
            return guest != nullptr && guest->state == PeepState::watching && (guest->currentSeat & kSeatFlagEncounter) != 0
                && !guest->peepFlags.has(PeepFlag::leavingPark) && guest->subState == 1
                && guest->var37 == QueueSlotVar37(QueueViewEdge(key), 0);
        }

        const AnimalObject* SpeciesObject(ObjectEntryIndex index)
        {
            auto* context = GetContext();
            return context == nullptr ? nullptr : context->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        }

        // The pen's animals of the offered species that could serve: the eligible ones that are not already booked for
        // a session and do not fly (a bird crosses between points by flight, never on foot to a kiosk's spot).
        std::vector<ServerCandidate> ServerCandidates(EnclosureId pen, ObjectEntryIndex species)
        {
            std::vector<ServerCandidate> candidates;
            for (const auto* animal : EntityList<Animal>())
            {
                if (animal->enclosure != pen || animal->speciesIndex != species || animal->isInEncounter() || animal->isHeld())
                    continue;
                const auto* object = SpeciesObject(animal->speciesIndex);
                if (object == nullptr || object->getSpecies().canFly())
                    continue;
                candidates.push_back(ServerCandidateOf(*animal, object->getSpecies()));
            }
            return candidates;
        }

        // Lets the serving animal go where it stands, if it is still the kiosk's.
        void ReleaseAnimal(GameState_t& gameState, EntityId id)
        {
            if (auto* animal = gameState.entities.getEntity<Animal>(id); animal != nullptr && animal->isInEncounter())
                animal->endEncounter();
        }

        // Ends the session where everyone stands (D-3338): the animal and the front guest are let go, the session is
        // idle again and the host is released. The rest of the queue keeps waiting.
        void AbortSession(GameState_t& gameState, const KioskKey& key)
        {
            auto& zoo = GetZooState(gameState);
            const auto* record = FindRecord(zoo.encounters, key);
            if (record == nullptr)
                return;
            const auto animal = record->animal;
            const auto front = record->queue.empty() ? EntityId::GetNull() : record->queue.front();
            ReleaseAnimal(gameState, animal);
            zoo.encounters = WithPhase(std::move(zoo.encounters), key, EncounterPhase::idle, EntityId::GetNull());
            if (!front.IsNull())
                ReleaseGuestInPlace(gameState, front);
            ReleaseHost(gameState, key);
        }

        // Everything a running session needs is still there: the hatch on an open pen, the front guest standing in place,
        // the keeper at the spot and the animal on its way or at the spot.
        bool IsSessionIntact(GameState_t& gameState, const KioskRecord& record)
        {
            const auto& zoo = GetZooState(gameState);
            if (!FindOpenKiosk(zoo, record.key).has_value() || record.queue.empty() || !IsHostReady(gameState, record))
                return false;
            const auto* animal = gameState.entities.getEntity<Animal>(record.animal);
            const bool hasAnimal = animal != nullptr && animal->isInEncounter() && animal->isHoused()
                && !animal->isInCare();
            return hasAnimal && IsInPlaceAtFront(gameState.entities.getEntity<Guest>(record.queue.front()), record.key);
        }

        void TryStart(GameState_t& gameState, const KioskRecord& record)
        {
            if (record.queue.empty() || !IsHostReady(gameState, record))
                return;
            auto& zoo = GetZooState(gameState);
            const auto open = FindOpenKiosk(zoo, record.key);
            if (!open.has_value())
                return;
            const auto* guest = gameState.entities.getEntity<Guest>(record.queue.front());
            if (!IsInPlaceAtFront(guest, record.key))
                return;
            // Cash or satisfaction may have moved since it joined, and the price with the pen's leading species: a guest
            // who can no longer afford it is sent on without a session.
            if (!IsGuestWilling(gameState, *guest, open->offer.price))
            {
                ReleaseGuestInPlace(gameState, guest->id);
                return;
            }
            const auto candidates = ServerCandidates(open->at.enclosure, open->offer.species);
            const auto server = PickServer(candidates);
            if (!server.has_value())
                return;
            auto* animal = gameState.entities.getEntity<Animal>(EntityId::FromUnderlying(*server));
            if (animal == nullptr)
                return;
            animal->goToEncounter(open->at.kiosk->spot);
            zoo.encounters = WithPhase(std::move(zoo.encounters), record.key, EncounterPhase::waitingForAnimal, animal->id);
        }

        void StartSession(GameState_t& gameState, const KioskRecord& record, const OpenKiosk& open)
        {
            auto* guest = gameState.entities.getEntity<Guest>(record.queue.front());
            auto* animal = gameState.entities.getEntity<Animal>(record.animal);
            const auto price = open.offer.price;
            // The guest pays when the session starts; a park without money asks for nothing (spendMoney needs money).
            if (!gameState.park.flags.has(ParkFlag::noMoney) && price > 0)
                guest->spendMoney(price, ExpenditureType::animalEncounters);
            animal->startEncounter(open.at.kiosk->facing, open.offer.kind == EncounterKind::feed);
            auto& zoo = GetZooState(gameState);
            // Paid means served: a session lost after this point never lets the guest buy a second one this visit.
            zoo.encounters = WithGuestServed(std::move(zoo.encounters), guest->id);
            zoo.encounters = WithPhase(std::move(zoo.encounters), record.key, EncounterPhase::inSession, record.animal);
        }

        void EndSession(GameState_t& gameState, const KioskRecord& record)
        {
            auto& zoo = GetZooState(gameState);
            const auto key = record.key;
            const auto guestId = record.queue.front();
            auto* guest = gameState.entities.getEntity<Guest>(guestId);
            auto* animal = gameState.entities.getEntity<Animal>(record.animal);
            guest->happinessTarget = HappinessAfterEncounter(guest->happinessTarget);
            guest->insertNewThought(PeepThoughtType::animalEncounter, static_cast<uint16_t>(animal->speciesIndex));
            animal->encountersToday = AddClamp<uint8_t>(animal->encountersToday, 1);
            animal->endEncounter();

            zoo.encounters = WithSale(std::move(zoo.encounters));
            zoo.encounters = WithPhase(std::move(zoo.encounters), key, EncounterPhase::idle, EntityId::GetNull());
            CountHostedSession(gameState, key);
            // The guest walks off from where it stands; those behind it move up on the next queue pass.
            ReleaseGuestInPlace(gameState, guestId);
        }

        void StepWaiting(GameState_t& gameState, const KioskRecord& record)
        {
            if (!IsSessionIntact(gameState, record) || record.phaseTicks >= kAnimalWaitTicks)
            {
                AbortSession(gameState, record.key);
                return;
            }
            auto& zoo = GetZooState(gameState);
            const auto* animal = gameState.entities.getEntity<Animal>(record.animal);
            if (animal->state == AnimalState::meeting)
            {
                StartSession(gameState, record, *FindOpenKiosk(zoo, record.key));
                return;
            }
            zoo.encounters = WithSessionTicked(std::move(zoo.encounters), record.key);
        }

        void StepRunning(GameState_t& gameState, const KioskRecord& record)
        {
            if (!IsSessionIntact(gameState, record))
            {
                AbortSession(gameState, record.key);
                return;
            }
            auto& zoo = GetZooState(gameState);
            zoo.encounters = WithHostTick(std::move(zoo.encounters));
            if (record.phaseTicks + 1 >= kSessionTicks)
            {
                EndSession(gameState, record);
                return;
            }
            zoo.encounters = WithSessionTicked(std::move(zoo.encounters), record.key);
        }

        // An animal still in an encounter that no running session lists (a load that lost the record, a session that
        // ended some other way) is let go where it stands.
        void ReleaseOrphanAnimals(GameState_t& gameState)
        {
            const auto& zoo = GetZooState(gameState);
            for (auto* animal : EntityList<Animal>())
            {
                if (!animal->isInEncounter())
                    continue;
                const bool isBooked = std::any_of(zoo.encounters.kiosks.begin(), zoo.encounters.kiosks.end(), [&](const auto& r) {
                    return r.phase != EncounterPhase::idle && r.animal == animal->id;
                });
                if (!isBooked)
                    animal->endEncounter();
            }
        }
    } // namespace

    uint8_t HappinessAfterEncounter(uint8_t target)
    {
        return static_cast<uint8_t>(std::min<int32_t>(target + kEncounterHappinessGain, kPeepMaxHappiness));
    }

    std::optional<OpenKiosk> FindOpenKiosk(const ZooState& zoo, const KioskKey& key)
    {
        const auto* kiosk = FindKiosk(zoo, key);
        if (kiosk == nullptr)
            return std::nullopt;
        const auto at = FindKioskAt(zoo, kiosk->pathTile, QueueViewEdge(key));
        if (!at.has_value())
            return std::nullopt;
        const auto offer = PenOffer(at->enclosure);
        if (!offer.has_value())
            return std::nullopt;
        return OpenKiosk{ *at, *offer };
    }

    bool HasOpenKiosk(const ZooState& zoo, EnclosureId pen)
    {
        const auto* habitat = zoo.findHabitat(pen);
        return habitat != nullptr && !habitat->kiosks.empty() && PenOffer(pen).has_value();
    }

    void TickEncounterSessions(GameState_t& gameState)
    {
        auto& zoo = GetZooState(gameState);
        ReleaseOrphanAnimals(gameState);
        if (zoo.encounters.kiosks.empty())
            return;
        std::vector<KioskKey> keys;
        keys.reserve(zoo.encounters.kiosks.size());
        for (const auto& record : zoo.encounters.kiosks)
            keys.push_back(record.key);
        for (const auto& key : keys)
        {
            // A step may drop or rewrite records, so each one is found afresh and its own copy is used.
            const auto* found = FindRecord(zoo.encounters, key);
            if (found == nullptr)
                continue;
            const KioskRecord record = *found;
            switch (record.phase)
            {
                case EncounterPhase::idle:
                    TryStart(gameState, record);
                    break;
                case EncounterPhase::waitingForAnimal:
                    StepWaiting(gameState, record);
                    break;
                case EncounterPhase::inSession:
                    StepRunning(gameState, record);
                    break;
                case EncounterPhase::count:
                    break;
            }
        }
    }

    void PruneServedGuests(GameState_t& gameState)
    {
        auto& served = GetZooState(gameState).encounters.servedGuests;
        std::erase_if(served, [&gameState](EntityId id) { return gameState.entities.getEntity<Guest>(id) == nullptr; });
    }
} // namespace OpenRCT2::Zoo
