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
#include <map>
#include <set>
#include <tuple>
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

        // An ill animal at or under this health is urgent: illness takes health away until the animal dies at 0 (D-2103),
        // and from half health that is about five days off, the walk across a big park (scale-160: about 70 steps, six
        // days, for the nearest vet to the patients that died untreated).
        constexpr uint8_t kUrgentHealth = 128;

        bool IsUrgent(const Animal& animal)
        {
            return animal.condition == AnimalCondition::ill && animal.health <= kUrgentHealth;
        }

        // An animal a vet could treat, the gates to reach it by, and whether it is urgent.
        struct PatientNeed
        {
            EntityId animal;
            std::vector<ViewEdge> gates;
            bool urgent{};
        };

        // Every animal a vet could treat, most in need first (lowest entity id among equals).
        std::vector<PatientNeed> PatientsByNeed(const EnclosureRegistry& enclosures)
        {
            std::vector<const Animal*> animals;
            for (const auto* animal : EntityList<Animal>())
                if (NeedsVet(*animal) && enclosures.get(animal->enclosure) != nullptr)
                    animals.push_back(animal);
            std::sort(animals.begin(), animals.end(), [](const auto* a, const auto* b) {
                if (MoreInNeed(*a, *b) || MoreInNeed(*b, *a))
                    return MoreInNeed(*a, *b);
                return a->id.ToUnderlying() < b->id.ToUnderlying();
            });
            std::vector<PatientNeed> patients;
            for (const auto* animal : animals)
            {
                std::vector<ViewEdge> gates;
                for (const auto& gate : enclosures.get(animal->enclosure)->gates)
                    if (!PenVisit::GateOpensOnWater(gate))
                        gates.push_back(gate);
                if (!gates.empty())
                    patients.push_back(PatientNeed{ animal->id, std::move(gates), IsUrgent(*animal) });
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

        // Every vet patrolling on a footpath. Vets choose their way only while patrolling there, so the vet asking is
        // always among them, and the list does not depend on which vet asks.
        std::vector<VetOnDuty> VetsOnDuty()
        {
            std::vector<VetOnDuty> vets;
            for (const auto* staff : EntityList<Staff>())
            {
                if (staff->assignedStaffType != StaffType::vet)
                    continue;
                if (staff->state != PeepState::patrolling || staff->getNextIsSurface())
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

        using TileKey = std::tuple<int32_t, int32_t, int32_t>;

        TileKey KeyOf(const TileCoordsXYZ& tile)
        {
            return { tile.x, tile.y, tile.z };
        }

        // A free vet's search reached a gate of a patient its patrol holds, `steps` along the path.
        struct Candidate
        {
            size_t vet{};
            size_t patient{};
            size_t gate{};
            uint32_t steps{};
            Direction firstStep{ kInvalidDirection };
        };

        // Every gate path tile of the patients `include` holds that one of `vets` may visit, with the (patient, gate)
        // pairs on it.
        std::map<TileKey, std::vector<std::pair<size_t, size_t>>> GatesToSearchFor(
            const std::vector<PatientNeed>& patients, const std::function<bool(size_t)>& include,
            const std::vector<const VetOnDuty*>& vets)
        {
            std::map<TileKey, std::vector<std::pair<size_t, size_t>>> gates;
            for (size_t patient = 0; patient < patients.size(); patient++)
                for (size_t gate = 0; include(patient) && gate < patients[patient].gates.size(); gate++)
                {
                    const auto& edge = patients[patient].gates[gate];
                    if (std::any_of(vets.begin(), vets.end(), [&](const auto* vet) { return InPatrol(*vet, edge); }))
                        gates[KeyOf(edge.pathTile)].emplace_back(patient, gate);
                }
            return gates;
        }

        // Who is taken so far, as AssignPatients matches its tiers.
        struct Matching
        {
            std::vector<bool> vetTaken;
            std::vector<bool> patientTaken;
            std::vector<VetAssignment> assignments;
        };

        /**
         * Matches the free vets not yet taken to the patients `inTier` holds, nearest (vet, patient) pair on foot first,
         * then the nearest of the rest, and so on (ties: the patient most in need, then the lowest vet id, then the pen's
         * first gate). One breadth-first search over the path graph from every such vet at once, each vet's wave on its
         * own, finds the pairs in order of steps; it ends once every vet or every patient in the tier is taken. A vet only
         * takes a patient by a gate its patrol holds, and only gates some free vet's patrol holds are looked for, so a
         * patient no free vet may take costs nothing; one no free vet can walk to is left.
         */
        void MatchNearest(
            const std::vector<PatientNeed>& patients, const std::vector<const VetOnDuty*>& free,
            const std::function<bool(const PatientNeed&)>& inTier, Matching& matching)
        {
            std::vector<const VetOnDuty*> untaken;
            for (size_t vet = 0; vet < free.size(); vet++)
                if (!matching.vetTaken[vet])
                    untaken.push_back(free[vet]);
            const auto gates = GatesToSearchFor(
                patients,
                [&](size_t patient) { return !matching.patientTaken[patient] && inTier(patients[patient]); }, untaken);
            // Only vets whose patrol holds one of the tier's gates search.
            const auto mayTakeAny = [&](size_t vet) {
                return std::any_of(gates.begin(), gates.end(), [&](const auto& entry) {
                    return std::any_of(entry.second.begin(), entry.second.end(), [&](const auto& pair) {
                        return InPatrol(*free[vet], patients[pair.first].gates[pair.second]);
                    });
                });
            };
            std::vector<size_t> vetOfStart;
            for (size_t vet = 0; vet < free.size(); vet++)
                if (!matching.vetTaken[vet] && mayTakeAny(vet))
                    vetOfStart.push_back(vet);
            std::vector<bool> inSearch(patients.size());
            for (const auto& [tile, onTile] : gates)
                for (const auto& [patient, gate] : onTile)
                    inSearch[patient] = true;
            size_t vetsLeft = vetOfStart.size();
            size_t patientsLeft = std::count(inSearch.begin(), inSearch.end(), true);
            if (vetsLeft == 0 || patientsLeft == 0)
                return;

            std::vector<Candidate> level;
            // Pairs the same number of steps apart are settled together, in tie order.
            const auto settle = [&] {
                std::sort(level.begin(), level.end(), [](const Candidate& a, const Candidate& b) {
                    return std::tie(a.patient, a.vet, a.gate) < std::tie(b.patient, b.vet, b.gate);
                });
                for (const auto& candidate : level)
                {
                    if (matching.vetTaken[candidate.vet] || matching.patientTaken[candidate.patient])
                        continue;
                    matching.vetTaken[candidate.vet] = true;
                    matching.patientTaken[candidate.patient] = true;
                    vetsLeft--;
                    patientsLeft--;
                    const auto& patient = patients[candidate.patient];
                    matching.assignments.push_back(VetAssignment{
                        free[candidate.vet]->id,
                        Patient{ patient.animal, patient.gates[candidate.gate], candidate.steps, candidate.firstStep } });
                }
                level.clear();
            };

            std::vector<FootpathRoute::Node> starts;
            for (const auto vet : vetOfStart)
                starts.push_back(free[vet]->node);
            uint32_t levelSteps = 0;
            FootpathRoute::Explore(
                starts,
                [&](const FootpathRoute::Reached& at) {
                    if (at.steps != levelSteps)
                    {
                        settle();
                        levelSteps = at.steps;
                    }
                    if (vetsLeft == 0 || patientsLeft == 0)
                        return FootpathRoute::Visit::stop;
                    const auto vet = vetOfStart[at.source];
                    if (matching.vetTaken[vet])
                        return FootpathRoute::Visit::prune;
                    if (const auto onTile = gates.find(KeyOf(at.node)); onTile != gates.end())
                        for (const auto& [patient, gate] : onTile->second)
                            if (!matching.patientTaken[patient] && InPatrol(*free[vet], patients[patient].gates[gate]))
                                level.push_back(Candidate{ vet, patient, gate, at.steps, at.firstStep });
                    return FootpathRoute::Visit::expand;
                },
                FootpathRoute::StaffStepsFrom);
            settle();
        }

        /**
         * Every vet's patient (M11, D-2110; walking distance M29c). Urgent patients (ill, at half health or under) are
         * matched first, then every patient left, each tier nearest pair on foot first (MatchNearest).
         *
         * Under overload the walking is what limits treatments, so outside the urgent tier need only breaks ties: a vet
         * does not walk past a near patient to a needier far one, and leaves its patient only for a nearer one, when
         * another vet is nearer it, or when an animal turns urgent. (Review: on scale-160 at 8x illness, need-first vets
         * walked 43 path tiles a treatment against 30; nearest-first alone left far patients to die untreated.)
         */
        // The patients with their gates cut to those some free vet can walk to: one search from every vet together, so a
        // patient no vet can reach costs one search of the network, however many vets there are, and the per-vet search
        // after it never looks for it.
        std::vector<PatientNeed> ReachablePatients(
            std::vector<PatientNeed> patients, const std::vector<const VetOnDuty*>& free)
        {
            std::set<TileKey> wanted;
            for (const auto& patient : patients)
                for (const auto& gate : patient.gates)
                    wanted.insert(KeyOf(gate.pathTile));
            std::set<TileKey> found;
            std::vector<FootpathRoute::Node> starts;
            for (const auto* vet : free)
                starts.push_back(vet->node);
            if (!wanted.empty())
                FootpathRoute::Explore(
                    starts,
                    [&](const FootpathRoute::Reached& at) {
                        if (wanted.count(KeyOf(at.node)) != 0)
                            found.insert(KeyOf(at.node));
                        return found.size() == wanted.size() ? FootpathRoute::Visit::stop : FootpathRoute::Visit::expand;
                    },
                    FootpathRoute::StaffStepsFrom, FootpathRoute::Waves::merged);
            for (auto& patient : patients)
                std::erase_if(patient.gates, [&](const ViewEdge& gate) { return found.count(KeyOf(gate.pathTile)) == 0; });
            return patients;
        }

        std::vector<VetAssignment> AssignPatients(const std::vector<PatientNeed>& patients, const std::vector<VetOnDuty>& vets)
        {
            std::vector<const VetOnDuty*> free;
            for (const auto& vet : vets)
                free.push_back(&vet);
            std::sort(free.begin(), free.end(), [](const auto* a, const auto* b) {
                return a->id.ToUnderlying() < b->id.ToUnderlying();
            });
            if (free.empty() || patients.empty())
                return {};
            const auto reachable = ReachablePatients(patients, free);
            Matching matching{ std::vector<bool>(free.size()), std::vector<bool>(reachable.size()), {} };
            MatchNearest(reachable, free, [](const PatientNeed& patient) { return patient.urgent; }, matching);
            MatchNearest(reachable, free, [](const PatientNeed&) { return true; }, matching);
            return std::move(matching.assignments);
        }

        // The patient `vet` should walk to next, and its first step there. Every vet's patient is worked out once a tick,
        // by the first vet to choose on it (entity order), from every vet patrolling on a path; each vet then routes to
        // its own patient's gate from where it stands now (review: a memo keyed on the vets' tiles missed on every
        // step). nullopt when it has none, or its patient was treated, died or can no longer be walked to.
        std::optional<Patient> PatientFor(const Staff& vet, ZooState& zoo, uint32_t tick)
        {
            auto& memo = zoo.patientAssignments;
            if (!memo.has_value() || memo->tick != tick)
                memo = PatientAssignmentMemo{ tick, AssignPatients(PatientsByNeed(zoo.enclosures), VetsOnDuty()) };
            const auto mine = std::find_if(memo->assignments.begin(), memo->assignments.end(), [&](const auto& assignment) {
                return assignment.vet == vet.id;
            });
            if (mine == memo->assignments.end())
                return std::nullopt;
            const auto* animal = AnimalById(mine->patient.animal);
            if (animal == nullptr || !NeedsVet(*animal))
                return std::nullopt;
            const TileCoordsXYZ here{ vet.nextLoc };
            const auto& gate = mine->patient.gate;
            const auto route = FootpathRoute::Search(
                { here }, [&gate](const FootpathRoute::Reached& at) { return at.node == gate.pathTile; },
                FootpathRoute::StaffStepsFrom);
            if (!route.has_value())
                return std::nullopt;
            return Patient{ mine->patient.animal, gate, route->steps, route->firstStep };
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
