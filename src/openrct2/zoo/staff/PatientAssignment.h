/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../entity/EntityBase.h"
#include "../../world/Location.hpp"
#include "../enclosure/EnclosureDetector.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace OpenRCT2::Zoo
{
    // An animal a vet could treat, the gate to reach it by, and the walk there: the footpath steps and the first one
    // to take (kInvalidDirection when the vet already stands on the gate's path tile).
    struct Patient
    {
        EntityId animal;
        ViewEdge gate;
        uint32_t steps{};
        Direction firstStep{ kInvalidDirection };
    };

    struct VetAssignment
    {
        EntityId vet;
        Patient patient;
    };

    /**
     * Every vet's patient as worked out on one tick, with what it was worked out from: the vets on duty (id, path
     * element) and the patients in order of need (id, urgent). A vet choosing on the same tick from the same vets and patients
     * reads it instead of searching again; the map and patrols only change between ticks, so the result is the one a
     * fresh search would give. Kept in ZooState, never saved (M29c).
     */
    struct PatientAssignmentMemo
    {
        uint32_t tick{};
        std::vector<std::pair<EntityId, TileCoordsXYZ>> vets;
        std::vector<std::pair<EntityId, bool>> patients;
        std::vector<VetAssignment> assignments;
    };
} // namespace OpenRCT2::Zoo
