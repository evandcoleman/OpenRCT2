/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Money.hpp"
#include "../../drawing/Colour.h"
#include "../../entity/EntityBase.h"
#include "../../world/Location.hpp"
#include "../enclosure/EnclosureDetector.h"
#include "FootpathRoute.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct Staff;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    class EnclosureRegistry;

    constexpr money64 kVetWage = 60.00_GBP;
    constexpr Drawing::Colour kVetColour = Drawing::Colour::lightBlue;
    constexpr std::string_view kVetAnimationsObjectId = "zoo.peep_animations.vet";
    // The treatment animation (the staffWatering slot) plays this many times per patient.
    constexpr uint8_t kTreatAnimationLoops = 3;

    // An animal a vet could treat, the gate to reach it by, and the walk there: the footpath steps and the first one
    // to take (kInvalidDirection when the vet already stands on the gate's path tile).
    struct Patient
    {
        EntityId animal;
        ViewEdge gate;
        uint32_t steps{};
        Direction firstStep{ kInvalidDirection };
    };

    // A vet free to take a patient: on a footpath, not in a pen.
    struct VetOnDuty
    {
        EntityId id;
        // The path element the vet stands on.
        TileCoordsXYZ node;
        // Gates on path tiles outside the vet's patrol are not its to visit.
        std::function<bool(const TileCoordsXY&)> inPatrol;
    };

    /**
     * The patient the vet `self` should walk to next, of the vets on duty in `vets` (`self` among them). Patients
     * are housed animals with a condition and no carer, behind a gate that does not open onto water. They are taken
     * in order of need (ill before injured, then the longest ill, then entity order), and each goes to the free vet
     * nearest it on foot whose patrol holds the gate: one breadth-first search over `stepsInto` from the patient's
     * gates, ending at that vet (ties: the first gate in the pen's order, then the lowest entity id). A patient no
     * free vet can walk to is skipped. nullopt when every patient went to another vet or none is left; the walk is
     * searched afresh on every call, so an edited path is routed round (M11, D-2110; walking distance M29c).
     */
    std::optional<Patient> FindPatient(
        const EnclosureRegistry& enclosures, EntityId self, const std::vector<VetOnDuty>& vets,
        const FootpathRoute::StepsFrom& stepsInto = FootpathRoute::StaffStepsInto);

    /**
     * Vet staff behaviour (StaffType::vet, M11, D-2110). Vets patrol footpaths; when an animal in a gated pen inside
     * their patrol falls ill or is injured, the nearest free vet on foot walks to the pen's gate by the shortest footpath
     * route (chosen afresh on every tile; M29c), claims the animal
     * (Animal::carerId) and goes in (PenVisit, TaskKind::treat). Next to the animal it holds still, facing the vet,
     * while the treatment animation plays; that clears the condition, counts a treatment and lets the animal go. A
     * patient that dies, escapes or is sold mid-visit ends the task and the vet walks out.
     */
    class VetBehaviour
    {
    public:
        // Staff::doPathFinding for a vet. Same contract: false when a new destination was set.
        static bool doPathFinding(Staff& vet);
        // Update for PeepState::tendingEnclosure.
        static void updateTreating(Staff& vet);
    };
} // namespace OpenRCT2::Zoo
