/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalCare.h"

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Staff.h"
#include "../entity/Animal.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        bool IsWorkingCarer(GameState_t& gameState, EntityId carer)
        {
            if (carer.IsNull())
                return false;
            const auto* staff = gameState.entities.getEntity<Staff>(carer);
            return staff != nullptr && staff->state == PeepState::tendingEnclosure;
        }
    } // namespace

    void SanitiseCareOnLoad(GameState_t& gameState)
    {
        for (auto* animal : EntityList<Animal>())
        {
            if (IsWorkingCarer(gameState, animal->carerId))
                continue;
            if (!animal->carerId.IsNull() || animal->isInCare())
                animal->releaseFromCarer();
        }
    }
} // namespace OpenRCT2::Zoo
