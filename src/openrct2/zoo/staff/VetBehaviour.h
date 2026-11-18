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

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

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

    // An animal a vet could treat and the gate to reach it by.
    struct Patient
    {
        EntityId animal;
        ViewEdge gate;
    };

    /**
     * The patient a vet standing on `vetTile` should treat next: a housed animal with a condition and no carer, in a
     * pen with a gate whose path tile `inPatrol` accepts. Nearest gate by tile distance wins; ties keep the first
     * animal in entity order and the first gate in the pen's order. nullopt when there is none (M11, D-2110).
     */
    std::optional<Patient> FindPatient(
        const EnclosureRegistry& enclosures, const TileCoordsXY& vetTile,
        const std::function<bool(const TileCoordsXY&)>& inPatrol);

    /**
     * Vet staff behaviour (StaffType::vet, M11, D-2110). Vets patrol footpaths; when an animal in a gated pen inside
     * their patrol falls ill or is injured, the nearest free vet walks to the pen's gate, claims the animal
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
