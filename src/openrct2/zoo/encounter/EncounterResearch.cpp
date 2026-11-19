/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EncounterResearch.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../object/Object.h"
#include "../../object/ObjectManager.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    bool IsEncountersGroupItem(const ResearchItem& item)
    {
        if (item.type != Research::EntryType::scenery)
            return false;
        auto* context = GetContext();
        if (context == nullptr)
            return false;
        const auto* object = context->GetObjectManager().GetLoadedObject(ObjectType::sceneryGroup, item.entryIndex);
        return object != nullptr && object->GetIdentifier() == kEncountersGroupId;
    }

    bool HasEncountersResearch(const GameState_t& gameState)
    {
        return std::any_of(gameState.researchItemsUninvented.begin(), gameState.researchItemsUninvented.end(), IsEncountersGroupItem)
            || std::any_of(gameState.researchItemsInvented.begin(), gameState.researchItemsInvented.end(), IsEncountersGroupItem);
    }
} // namespace OpenRCT2::Zoo
