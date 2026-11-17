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
#include "../object/ObjectManager.h"
#include "ZooState.h"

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
} // namespace OpenRCT2::Zoo
