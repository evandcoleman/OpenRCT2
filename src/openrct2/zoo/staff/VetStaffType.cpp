/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "VetStaffType.h"

#include "../../entity/StaffTypeRegistry.h"
#include "../../localisation/StringIds.h"
#include "StaffTaskText.h"
#include "VetBehaviour.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        // The vet's sprite carries the same slots as the keeper's; staffWatering is its treatment (D-2110).
        const EnumMap<PeepAnimationType> kVetAnimations(
            {
                { "walking", PeepAnimationType::walking },
                { "watchRide", PeepAnimationType::watchRide },
                { "hanging", PeepAnimationType::hanging },
                { "drowning", PeepAnimationType::drowning },
                { "staffWatering", PeepAnimationType::staffWatering },
            });

        bool UpdateVetState(Staff& vet)
        {
            if (vet.state != PeepState::tendingEnclosure)
                return false;
            VetBehaviour::updateTreating(vet);
            return true;
        }

        const StaffTypeDescriptor kVet{
            .type = StaffType::vet,
            .scriptName = "vet",
            .animationPeepType = AnimationPeepType::vet,
            .animationObjectName = "vet",
            .availableAnimations = &kVetAnimations,
            .wage = kVetWage,
            .doPathFinding = VetBehaviour::doPathFinding,
            // Fixed, like the keeper's, until the park saves module staff colours.
            .colour = [](const GameState_t&) { return kVetColour; },
            .updateState = UpdateVetState,
            .describeAction = StaffTaskText,
            .nameStringId = STR_ZOO_VET_X,
            .pluralStringId = STR_ZOO_VET_PLURAL,
            .singularStringId = STR_ZOO_VET_SINGULAR,
            .hireStringId = STR_ZOO_HIRE_VET,
        };
    } // namespace

    const StaffTypeDescriptor& GetVetStaffTypeDescriptor()
    {
        return kVet;
    }
} // namespace OpenRCT2::Zoo
