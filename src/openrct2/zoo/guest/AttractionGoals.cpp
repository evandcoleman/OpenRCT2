/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AttractionGoals.h"

#include "../../GameState.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Guest.h"

namespace OpenRCT2::Zoo
{
    AttractionGoals::AttractionGoals(Entries entries)
        : _entries(std::move(entries))
    {
    }

    std::optional<Sim::AttractionGoal> AttractionGoals::find(EntityId guest, uint32_t peepId) const
    {
        const auto it = _entries.find(guest);
        if (it == _entries.end() || it->second.peepId != peepId)
            return std::nullopt;
        return it->second.goal;
    }

    void AttractionGoals::set(EntityId guest, uint32_t peepId, const Sim::AttractionGoal& goal)
    {
        _entries[guest] = GuestGoal{ peepId, goal };
    }

    void AttractionGoals::clear(EntityId guest)
    {
        _entries.erase(guest);
    }

    void AttractionGoals::pruneDeparted(GameState_t& gameState)
    {
        std::erase_if(_entries, [&gameState](const auto& entry) {
            const auto* guest = gameState.entities.getEntity<Guest>(entry.first);
            return guest == nullptr || guest->peepId != entry.second.peepId;
        });
    }
} // namespace OpenRCT2::Zoo
