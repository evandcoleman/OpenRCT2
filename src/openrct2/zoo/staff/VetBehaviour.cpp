/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The vet (M11, D-2110): through a gate to a claimed patient, treat it, back out. The walking is PenVisit's.

#include "VetBehaviour.h"

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Staff.h"
#include "../ZooState.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/Animal.h"
#include "PenVisit.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr TileCoordsXY kStep[kNumOrthogonalDirections] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };

        // The visit's counter is 1 once the patient is treated: the vet heads out.
        constexpr uint8_t kTreated = 1;

        bool NeedsVet(const Animal& animal)
        {
            // A held animal is in a player's hand: no vet goes to its old spot (D-3484).
            return animal.condition != AnimalCondition::none && animal.carerId.IsNull() && animal.isHoused()
                && !animal.isInCare() && !animal.isHeld();
        }

        TileCoordsXY TileOfAnimal(const Animal& animal)
        {
            return TileCoordsXY{ CoordsXY{ animal.x, animal.y } };
        }

        // The vet's claimed patient, while it is still in this pen; null once it died, was sold or got out.
        Animal* PatientIn(const Staff& vet, const Enclosure& pen)
        {
            for (auto* animal : EntityList<Animal>())
                if (animal->carerId == vet.id)
                    return animal->enclosure == pen.id && animal->isHoused() ? animal : nullptr;
            return nullptr;
        }

        void LetGo(const Staff& vet)
        {
            for (auto* animal : EntityList<Animal>())
                if (animal->carerId == vet.id)
                    animal->releaseFromCarer();
        }

        // The facing from `here` toward the patient on `there`, when it is on this tile or the next one over.
        std::optional<Direction> FacingToward(const Staff& vet, const TileCoordsXY& here, const TileCoordsXY& there)
        {
            if (there == here)
                return static_cast<Direction>(vet.orientation >> 3);
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
                if (here + kStep[d] == there)
                    return d;
            return std::nullopt;
        }

        std::optional<Direction> TreatHere(Staff& vet, const Enclosure& pen, const TileCoordsXY& here)
        {
            if (PenVisit::Counter(vet) >= kTreated)
                return std::nullopt;
            auto* patient = PatientIn(vet, pen);
            if (patient == nullptr)
                return std::nullopt;
            const auto facing = FacingToward(vet, here, TileOfAnimal(*patient));
            if (facing.has_value())
                patient->holdForTreatment(DirectionReverse(*facing));
            return facing;
        }

        std::optional<TileCoordsXY> PatientTile(Staff& vet, const Enclosure& pen, const TileCoordsXY&)
        {
            if (PenVisit::Counter(vet) >= kTreated)
                return std::nullopt;
            const auto* patient = PatientIn(vet, pen);
            if (patient == nullptr)
            {
                // Died, sold or got out: nothing to do here any more.
                LetGo(vet);
                return std::nullopt;
            }
            return TileOfAnimal(*patient);
        }

        void Treat(Staff& vet, const TileCoordsXY&)
        {
            for (auto* animal : EntityList<Animal>())
            {
                if (animal->carerId != vet.id)
                    continue;
                animal->condition = AnimalCondition::none;
                animal->conditionDays = 0;
                animal->releaseFromCarer();
                GetZooState(getGameState()).careTotals.treatments++;
                // The vet's first statistic counts treatments (the keeper's counts feeds).
                vet.staffAnimalsFed++;
            }
            PenVisit::SetCounter(vet, kTreated);
        }

        const PenVisit::Task& TreatTask()
        {
            static const PenVisit::Task task{
                .workAction = PeepActionType::staffWatering,
                .workLoops = kTreatAnimationLoops,
                .workHere = TreatHere,
                .goal = PatientTile,
                .giveUp = [](Staff& vet) { LetGo(vet); },
                .finishWork = Treat,
            };
            return task;
        }

        // Ill before injured (only illness kills), then the longest ill.
        bool MoreInNeed(const Animal& a, const Animal& b)
        {
            const bool aIll = a.condition == AnimalCondition::ill;
            const bool bIll = b.condition == AnimalCondition::ill;
            if (aIll != bIll)
                return aIll;
            return a.conditionDays > b.conditionDays;
        }

        // Every animal a vet could treat, most in need first (entity order among equals), with the gates to reach it by.
        std::vector<std::pair<EntityId, std::vector<ViewEdge>>> PatientsByNeed(const EnclosureRegistry& enclosures)
        {
            std::vector<const Animal*> animals;
            for (const auto* animal : EntityList<Animal>())
                if (NeedsVet(*animal) && enclosures.get(animal->enclosure) != nullptr)
                    animals.push_back(animal);
            std::stable_sort(animals.begin(), animals.end(), [](const auto* a, const auto* b) { return MoreInNeed(*a, *b); });
            std::vector<std::pair<EntityId, std::vector<ViewEdge>>> patients;
            for (const auto* animal : animals)
            {
                std::vector<ViewEdge> gates;
                for (const auto& gate : enclosures.get(animal->enclosure)->gates)
                    if (!PenVisit::GateOpensOnWater(gate))
                        gates.push_back(gate);
                if (!gates.empty())
                    patients.emplace_back(animal->id, std::move(gates));
            }
            return patients;
        }

        // `self` and every other vet patrolling on a footpath.
        std::vector<VetOnDuty> VetsOnDuty(const Staff& self)
        {
            std::vector<VetOnDuty> vets;
            for (const auto* staff : EntityList<Staff>())
            {
                if (staff->assignedStaffType != StaffType::vet)
                    continue;
                if (staff != &self && (staff->state != PeepState::patrolling || staff->getNextIsSurface()))
                    continue;
                vets.push_back(VetOnDuty{ staff->id, TileCoordsXYZ{ staff->nextLoc }, [staff](const TileCoordsXY& tile) {
                                             return staff->isLocationInPatrol(tile.toCoordsXY());
                                         } });
            }
            return vets;
        }

        Animal* AnimalById(EntityId id)
        {
            return getGameState().entities.getEntity<Animal>(id);
        }
    } // namespace

    std::optional<Patient> FindPatient(
        const EnclosureRegistry& enclosures, EntityId self, const std::vector<VetOnDuty>& vets,
        const FootpathRoute::StepsFrom& stepsInto)
    {
        std::vector<const VetOnDuty*> free;
        for (const auto& vet : vets)
            free.push_back(&vet);
        std::sort(free.begin(), free.end(), [](const auto* a, const auto* b) { return a->id.ToUnderlying() < b->id.ToUnderlying(); });

        for (const auto& [animal, gates] : PatientsByNeed(enclosures))
        {
            if (free.empty())
                break;
            std::vector<FootpathRoute::Node> starts;
            for (const auto& gate : gates)
                starts.push_back(gate.pathTile);
            const VetOnDuty* taker = nullptr;
            const auto reached = FootpathRoute::Search(
                starts,
                [&](const FootpathRoute::Reached& at) {
                    const auto& pathTile = gates[at.source].pathTile;
                    const auto vet = std::find_if(free.begin(), free.end(), [&](const auto* candidate) {
                        return candidate->node == at.node && candidate->inPatrol({ pathTile.x, pathTile.y });
                    });
                    taker = vet == free.end() ? nullptr : *vet;
                    return taker != nullptr;
                },
                stepsInto);
            if (!reached.has_value())
                continue;
            if (taker->id == self)
            {
                const auto firstStep = reached->cameFrom == kInvalidDirection ? kInvalidDirection
                                                                              : DirectionReverse(reached->cameFrom);
                return Patient{ animal, gates[reached->source], reached->steps, firstStep };
            }
            free.erase(std::find(free.begin(), free.end(), taker));
        }
        return std::nullopt;
    }

    bool VetBehaviour::doPathFinding(Staff& vet)
    {
        if (vet.getNextIsSurface())
        {
            // Off the path inside a fence ring (dropped into a pen, D-3524): walk out by the gate first.
            if (PenVisit::EscapeIfWalledIn(vet, PenVisit::TaskKind::treat))
                return false;
            return vet.doMiscPathFinding();
        }
        const auto& zoo = GetZooState(getGameState());
        const TileCoordsXYZ here{ vet.nextLoc };
        const auto patient = FindPatient(zoo.enclosures, vet.id, VetsOnDuty(vet));
        if (!patient.has_value())
            return vet.doMiscPathFinding();
        if (patient->firstStep != kInvalidDirection)
        {
            // One step along the shortest route; the next tile chooses again, so a removed path is routed round.
            PenVisit::StepToward(vet, patient->firstStep);
            return false;
        }
        // At the gate: the claim keeps every other vet away from this animal (one carer per animal).
        if (auto* animal = AnimalById(patient->animal))
            animal->carerId = vet.id;
        return PenVisit::GoInBy(vet, here, patient->gate, PenVisit::TaskKind::treat);
    }

    void VetBehaviour::updateTreating(Staff& vet)
    {
        PenVisit::Update(vet, TreatTask());
    }
} // namespace OpenRCT2::Zoo
