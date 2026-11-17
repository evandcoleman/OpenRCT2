/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "GuestViewHistory.h"

#include "../../GameState.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Guest.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        template<typename T>
        bool SortedContains(const std::vector<T>& list, const T& value)
        {
            return std::binary_search(list.begin(), list.end(), value);
        }

        template<typename T>
        void SortedInsert(std::vector<T>& list, const T& value, size_t cap)
        {
            const auto it = std::lower_bound(list.begin(), list.end(), value);
            if ((it != list.end() && *it == value) || list.size() >= cap)
                return;
            list.insert(it, value);
        }
    } // namespace

    bool GuestViewRecord::hasViewed(EnclosureId pen) const
    {
        return SortedContains(viewedPens, pen);
    }

    bool GuestViewRecord::hasSeen(ObjectEntryIndex species) const
    {
        return SortedContains(seenSpecies, species);
    }

    bool GuestViewRecord::hasGivenUp(EnclosureId pen) const
    {
        return SortedContains(gaveUpPens, pen);
    }

    bool GuestViewRecord::isFull() const
    {
        return viewedPens.size() >= kMaxViewedPensPerGuest || gaveUpPens.size() >= kMaxGaveUpPensPerGuest;
    }

    void GuestViewRecord::addViewedPen(EnclosureId pen)
    {
        SortedInsert(viewedPens, pen, kMaxViewedPensPerGuest);
    }

    void GuestViewRecord::addSeenSpecies(ObjectEntryIndex species)
    {
        SortedInsert(seenSpecies, species, kMaxSeenSpeciesPerGuest);
    }

    void GuestViewRecord::addGaveUpPen(EnclosureId pen)
    {
        SortedInsert(gaveUpPens, pen, kMaxGaveUpPensPerGuest);
    }

    GuestViewHistory::GuestViewHistory(Records records)
        : _records(std::move(records))
    {
    }

    const GuestViewRecord* GuestViewHistory::find(EntityId guest, uint32_t peepId) const
    {
        const auto it = _records.find(guest);
        return it != _records.end() && it->second.peepId == peepId ? &it->second : nullptr;
    }

    GuestViewRecord& GuestViewHistory::recordFor(EntityId guest, uint32_t peepId)
    {
        auto& record = _records[guest];
        if (record.peepId != peepId)
        {
            record = GuestViewRecord{};
            record.peepId = peepId;
        }
        return record;
    }

    void GuestViewHistory::pruneDeparted(GameState_t& gameState)
    {
        std::erase_if(_records, [&gameState](const auto& entry) {
            const auto* guest = gameState.entities.getEntity<Guest>(entry.first);
            return guest == nullptr || guest->peepId != entry.second.peepId;
        });
    }
} // namespace OpenRCT2::Zoo
