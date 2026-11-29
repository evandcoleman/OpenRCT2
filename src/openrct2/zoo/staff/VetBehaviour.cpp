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
#include "FootpathRoute.h"
#include "PatientAssignment.h"
#include "PenVisit.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <optional>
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

        // An animal a vet could treat and the gates to reach it by.
        struct PatientNeed
        {
            EntityId animal;
            std::vector<ViewEdge> gates;
        };

        // Every animal a vet could treat, most in need first (entity order among equals).
        std::vector<PatientNeed> PatientsByNeed(const EnclosureRegistry& enclosures)
        {
            std::vector<const Animal*> animals;
            for (const auto* animal : EntityList<Animal>())
                if (NeedsVet(*animal) && enclosures.get(animal->enclosure) != nullptr)
                    animals.push_back(animal);
            std::stable_sort(animals.begin(), animals.end(), [](const auto* a, const auto* b) { return MoreInNeed(*a, *b); });
            std::vector<PatientNeed> patients;
            for (const auto* animal : animals)
            {
                std::vector<ViewEdge> gates;
                for (const auto& gate : enclosures.get(animal->enclosure)->gates)
                    if (!PenVisit::GateOpensOnWater(gate))
                        gates.push_back(gate);
                if (!gates.empty())
                    patients.push_back(PatientNeed{ animal->id, std::move(gates) });
            }
            return patients;
        }

        // A vet free to take a patient: on a footpath, not in a pen.
        struct VetOnDuty
        {
            EntityId id;
            // The path element the vet stands on.
            TileCoordsXYZ node;
            // Gates on path tiles outside the vet's patrol are not its to visit.
            std::function<bool(const TileCoordsXY&)> inPatrol;
        };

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

        bool InPatrol(const VetOnDuty& vet, const ViewEdge& gate)
        {
            return vet.inPatrol({ gate.pathTile.x, gate.pathTile.y });
        }

        /**
         * Every vet's patient. Patients are taken in order of need, and each goes to the free vet nearest it on foot
         * whose patrol holds the gate: one breadth-first search over the path graph walked backwards from the gates,
         * ending at that vet (ties: the first gate in the pen's order, then the lowest entity id). Only gates some free
         * vet's patrol holds are searched from, so a patient no free vet may take costs no search; one no free vet can
         * walk to is skipped (M11, D-2110; walking distance M29c).
         */
        std::vector<VetAssignment> AssignPatients(const std::vector<PatientNeed>& patients, const std::vector<VetOnDuty>& vets)
        {
            std::vector<const VetOnDuty*> free;
            for (const auto& vet : vets)
                free.push_back(&vet);
            std::sort(free.begin(), free.end(), [](const auto* a, const auto* b) {
                return a->id.ToUnderlying() < b->id.ToUnderlying();
            });

            std::vector<VetAssignment> assignments;
            for (const auto& patient : patients)
            {
                if (free.empty())
                    break;
                std::vector<ViewEdge> gates;
                std::copy_if(patient.gates.begin(), patient.gates.end(), std::back_inserter(gates), [&](const ViewEdge& gate) {
                    return std::any_of(free.begin(), free.end(), [&](const auto* vet) { return InPatrol(*vet, gate); });
                });
                if (gates.empty())
                    continue;
                std::vector<FootpathRoute::Node> starts;
                for (const auto& gate : gates)
                    starts.push_back(gate.pathTile);
                const VetOnDuty* taker = nullptr;
                const auto reached = FootpathRoute::Search(
                    starts,
                    [&](const FootpathRoute::Reached& at) {
                        const auto vet = std::find_if(free.begin(), free.end(), [&](const auto* candidate) {
                            return candidate->node == at.node && InPatrol(*candidate, gates[at.source]);
                        });
                        taker = vet == free.end() ? nullptr : *vet;
                        return taker != nullptr;
                    },
                    FootpathRoute::StaffStepsInto);
                if (!reached.has_value())
                    continue;
                const auto firstStep = reached->cameFrom == kInvalidDirection ? kInvalidDirection
                                                                              : DirectionReverse(reached->cameFrom);
                assignments.push_back(
                    VetAssignment{ taker->id, Patient{ patient.animal, gates[reached->source], reached->steps, firstStep } });
                free.erase(std::find(free.begin(), free.end(), taker));
            }
            return assignments;
        }

        // The patient `vet` should walk to next. Worked out once a tick for all vets (review P1-2): every vet choosing
        // on the same tick from the same vets and patients shares one assignment from the memo.
        std::optional<Patient> PatientFor(const Staff& vet, ZooState& zoo, uint32_t tick)
        {
            const auto vets = VetsOnDuty(vet);
            const auto patients = PatientsByNeed(zoo.enclosures);
            std::vector<std::pair<EntityId, TileCoordsXYZ>> vetKey;
            for (const auto& onDuty : vets)
                vetKey.emplace_back(onDuty.id, onDuty.node);
            std::vector<EntityId> patientKey;
            for (const auto& patient : patients)
                patientKey.push_back(patient.animal);

            auto& memo = zoo.patientAssignments;
            if (!memo.has_value() || memo->tick != tick || memo->vets != vetKey || memo->patients != patientKey)
                memo = PatientAssignmentMemo{ tick, std::move(vetKey), std::move(patientKey), AssignPatients(patients, vets) };
            for (const auto& assignment : memo->assignments)
                if (assignment.vet == vet.id)
                    return assignment.patient;
            return std::nullopt;
        }
    } // namespace

    bool VetBehaviour::doPathFinding(Staff& vet)
    {
        if (vet.getNextIsSurface())
        {
            // Off the path inside a fence ring (dropped into a pen, D-3524): walk out by the gate first.
            if (PenVisit::EscapeIfWalledIn(vet, PenVisit::TaskKind::treat))
                return false;
            return vet.doMiscPathFinding();
        }
        auto& gameState = getGameState();
        const TileCoordsXYZ here{ vet.nextLoc };
        const auto patient = PatientFor(vet, GetZooState(gameState), gameState.currentTicks);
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
