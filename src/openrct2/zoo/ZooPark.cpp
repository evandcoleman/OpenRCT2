/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooPark.h"

#include "../Context.h"
#include "../GameState.h"
#include "../object/ObjectLimits.h"
#include "../object/ObjectEntryManager.h"
#include "../object/ObjectManager.h"
#include "../object/SceneryGroupEntry.h"
#include "../world/ScenerySelection.h"
#include "ZooState.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    bool IsZooPark(const SpeciesLookup& lookup)
    {
        for (ObjectEntryIndex i = 0; i < kMaxAnimalObjects; i++)
        {
            if (lookup(i) != nullptr)
                return true;
        }
        return false;
    }

    bool IsZooPark()
    {
        auto* context = GetContext();
        if (context == nullptr)
            return false;
        auto& objectManager = context->GetObjectManager();
        return IsZooPark([&objectManager](ObjectEntryIndex index) {
            return objectManager.GetLoadedObject<AnimalObject>(index);
        });
    }

    bool RidesHidden(const GameState_t& gameState, const SpeciesLookup& lookup)
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        const bool ridesEnabled = zoo != nullptr && zoo->features.ridesEnabled;
        return !ridesEnabled && IsZooPark(lookup);
    }

    static bool IsZooObject(const Object* object)
    {
        return object != nullptr && object->GetIdentifier().starts_with("zoo.");
    }

    bool IsSceneryGroupFoldedIntoZooGroup(ObjectEntryIndex groupIndex)
    {
        auto* context = GetContext();
        if (context == nullptr || !IsZooPark())
            return false;
        auto& objectManager = context->GetObjectManager();
        const auto* group = ObjectEntryManager::GetObjectEntry<SceneryGroupEntry>(groupIndex);
        if (group == nullptr || group->SceneryEntries.empty()
            || IsZooObject(objectManager.GetLoadedObject(ObjectType::sceneryGroup, groupIndex)))
            return false;
        // Every member the park loaded must already be on a zoo tab.
        return std::ranges::all_of(group->SceneryEntries, [&](const ScenerySelection& member) {
            for (ObjectEntryIndex i = 0; i < kMaxSceneryGroupObjects; i++)
            {
                const auto* zooGroup = ObjectEntryManager::GetObjectEntry<SceneryGroupEntry>(i);
                if (zooGroup == nullptr || !IsZooObject(objectManager.GetLoadedObject(ObjectType::sceneryGroup, i)))
                    continue;
                if (std::ranges::find(zooGroup->SceneryEntries, member) != zooGroup->SceneryEntries.end())
                    return true;
            }
            return false;
        });
    }
} // namespace OpenRCT2::Zoo
