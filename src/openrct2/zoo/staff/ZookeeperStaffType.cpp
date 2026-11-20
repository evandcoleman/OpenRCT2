/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZookeeperStaffType.h"

#include "../../entity/StaffTypeRegistry.h"
#include "../../localisation/StringIds.h"
#include "StaffTaskText.h"
#include "ZookeeperBehaviour.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        // staffWatering is the keeper's "feed" animation, so the fixed PeepAnimations::animations
        // table needs no new slot (D-111).
        const EnumMap<PeepAnimationType> kZookeeperAnimations(
            {
                { "walking", PeepAnimationType::walking },
                { "watchRide", PeepAnimationType::watchRide },
                { "hanging", PeepAnimationType::hanging },
                { "drowning", PeepAnimationType::drowning },
                { "staffWatering", PeepAnimationType::staffWatering },
            });

        bool UpdateZookeeperState(Staff& keeper)
        {
            switch (keeper.state)
            {
                case PeepState::feedingAnimals:
                    ZookeeperBehaviour::updateFeeding(keeper);
                    return true;
                case PeepState::tendingEnclosure:
                    ZookeeperBehaviour::updateTending(keeper);
                    return true;
                case PeepState::hostingEncounter:
                    ZookeeperBehaviour::updateHosting(keeper);
                    return true;
                case PeepState::servicingTanks:
                    ZookeeperBehaviour::updateServicing(keeper);
                    return true;
                default:
                    return false;
            }
        }

        const StaffTypeDescriptor kZookeeper{
            .type = StaffType::zookeeper,
            .scriptName = "zookeeper",
            .animationPeepType = AnimationPeepType::zookeeper,
            .animationObjectName = "zookeeper",
            .availableAnimations = &kZookeeperAnimations,
            .wage = kZookeeperWage,
            .doPathFinding = ZookeeperBehaviour::doPathFinding,
            // Fixed until the park gains a saved zookeeper colour.
            .colour = [](const GameState_t&) { return kZookeeperColour; },
            .updateState = UpdateZookeeperState,
            .describeAction = StaffTaskText,
            .nameStringId = STR_ZOO_ZOOKEEPER_X,
            .pluralStringId = STR_ZOO_ZOOKEEPER_PLURAL,
            .singularStringId = STR_ZOO_ZOOKEEPER_SINGULAR,
            .hireStringId = STR_ZOO_HIRE_ZOOKEEPER,
        };
    } // namespace

    const StaffTypeDescriptor& GetZookeeperStaffTypeDescriptor()
    {
        return kZookeeper;
    }
} // namespace OpenRCT2::Zoo
