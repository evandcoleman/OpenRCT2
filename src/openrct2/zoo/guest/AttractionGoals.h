/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../Identifiers.h"
#include "../../sim/Attraction.h"

#include <cstdint>
#include <map>
#include <optional>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    struct GuestGoal
    {
        uint32_t peepId{}; // Peep::peepId: entity ids are reused once a guest leaves
        Sim::AttractionGoal goal;

        bool operator==(const GuestGoal&) const = default;
    };

    /**
     * The enclosure each guest is heading for, keyed by entity id (D-1502). Kept here rather than on
     * Guest, so the core guest and its save format are unchanged. Ordered map: deterministic.
     */
    class AttractionGoals
    {
    public:
        using Entries = std::map<EntityId, GuestGoal>;

        AttractionGoals() = default;
        explicit AttractionGoals(Entries entries);

        // nullopt when the guest has no goal, or the entry belongs to an earlier guest with this id.
        [[nodiscard]] std::optional<Sim::AttractionGoal> find(EntityId guest, uint32_t peepId) const;
        void set(EntityId guest, uint32_t peepId, const Sim::AttractionGoal& goal);
        void clear(EntityId guest);
        // Drops goals whose guest has left the park (no such guest, or another peepId).
        void pruneDeparted(GameState_t& gameState);
        // Drops goals at enclosures `exists` no longer knows (a pen opened up or emptied).
        template<typename TPredicate>
        void dropUnless(TPredicate exists)
        {
            std::erase_if(_entries, [&exists](const auto& entry) { return !exists(entry.second.goal.ref); });
        }

        [[nodiscard]] const Entries& entries() const
        {
            return _entries;
        }

        bool operator==(const AttractionGoals&) const = default;

    private:
        Entries _entries;
    };
} // namespace OpenRCT2::Zoo
