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

#include <cstdint>
#include <string_view>

namespace OpenRCT2
{
    struct GameState_t;
    struct Staff;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    constexpr money64 kVetWage = 60.00_GBP;
    constexpr Drawing::Colour kVetColour = Drawing::Colour::lightBlue;
    constexpr std::string_view kVetAnimationsObjectId = "zoo.peep_animations.vet";
    // The treatment animation (the staffWatering slot) plays this many times per patient.
    constexpr uint8_t kTreatAnimationLoops = 3;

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
