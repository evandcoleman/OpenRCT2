/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ViewCooldowns.h"

#include <iterator>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Tick counters wrap; compare by signed distance.
        bool IsBefore(uint32_t now, uint32_t until)
        {
            return static_cast<int32_t>(until - now) > 0;
        }
    } // namespace

    ViewCooldowns::ViewCooldowns(Entries entries)
        : _entries(std::move(entries))
    {
    }

    bool ViewCooldowns::isCoolingDown(EntityId guest, EnclosureId enclosure, uint32_t now) const
    {
        const auto it = _entries.find({ guest, enclosure });
        return it != _entries.end() && IsBefore(now, it->second);
    }

    void ViewCooldowns::start(EntityId guest, EnclosureId enclosure, uint32_t now)
    {
        std::erase_if(_entries, [now](const auto& entry) { return !IsBefore(now, entry.second); });
        _entries[{ guest, enclosure }] = now + kRepeatViewCooldownTicks;
    }
} // namespace OpenRCT2::Zoo
