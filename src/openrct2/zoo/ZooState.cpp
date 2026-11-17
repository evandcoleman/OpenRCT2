/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooState.h"

#include "../GameState.h"
#include "../entity/EntityList.h"
#include "entity/Animal.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    ZooState& GetZooState(GameState_t& gameState)
    {
        return gameState.modules.getOrCreate<ZooState>();
    }

    const EnclosureHabitat* ZooState::findHabitat(EnclosureId id) const
    {
        const auto it = std::lower_bound(
            habitats.begin(), habitats.end(), id, [](const EnclosureHabitat& h, EnclosureId key) { return h.id < key; });
        return it != habitats.end() && it->id == id ? &*it : nullptr;
    }

    std::vector<EnclosureHeadcount> CountAnimalsByEnclosure()
    {
        std::vector<EnclosureHeadcount> counts;
        for (const auto* animal : EntityList<Animal>())
        {
            if (animal->enclosure.IsNull())
                continue;
            auto it = std::lower_bound(
                counts.begin(), counts.end(), animal->enclosure,
                [](const EnclosureHeadcount& h, EnclosureId id) { return h.enclosure < id; });
            if (it == counts.end() || it->enclosure != animal->enclosure)
                it = counts.insert(it, { animal->enclosure, 0 });
            it->animals++;
        }
        return counts;
    }
} // namespace OpenRCT2::Zoo
