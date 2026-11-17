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
#include "../ZooIdentifiers.h"

#include <cstdint>
#include <map>
#include <utility>

namespace OpenRCT2::Zoo
{
    // After a completed view, the same guest won't view the same enclosure again for this long
    // (about two in-game days; D-805).
    constexpr uint32_t kRepeatViewCooldownTicks = 1024;

    /**
     * Which guest viewed which enclosure recently, and until which tick it can't view it again.
     * Ordered map, so saves and iteration are deterministic. Expired entries are dropped when a
     * new view starts a cooldown, so the map only holds views from the last cooldown window.
     */
    class ViewCooldowns
    {
    public:
        using Key = std::pair<EntityId, EnclosureId>;
        using Entries = std::map<Key, uint32_t>; // -> first tick the guest may view again

        ViewCooldowns() = default;
        explicit ViewCooldowns(Entries entries);

        [[nodiscard]] bool isCoolingDown(EntityId guest, EnclosureId enclosure, uint32_t now) const;
        void start(EntityId guest, EnclosureId enclosure, uint32_t now);

        [[nodiscard]] const Entries& entries() const
        {
            return _entries;
        }

        bool operator==(const ViewCooldowns&) const = default;

    private:
        Entries _entries;
    };
} // namespace OpenRCT2::Zoo
