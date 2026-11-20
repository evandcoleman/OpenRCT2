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
#include "../../object/ObjectTypes.h"
#include "../ZooIdentifiers.h"

#include <cstdint>
#include <map>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    // Per guest, per visit (D-1505). Past the caps a guest still views pens; it just stops remembering.
    constexpr size_t kMaxViewedPensPerGuest = 32;
    constexpr size_t kMaxSeenSpeciesPerGuest = 32;
    constexpr size_t kMaxGaveUpPensPerGuest = 32;
    // More guest records than this in a file is corrupt (entity ids are 16-bit).
    constexpr size_t kMaxGuestRecords = 65535;

    // What one guest has viewed this visit, and its favourite species (cf. favouriteRide).
    // GuestUpdateFavouriteRide's happiness bar for adopting a favourite species (D-1505).
    constexpr uint8_t kFavouriteHappiness = 160;

    struct GuestViewRecord
    {
        // Peep::peepId of the guest the record belongs to: entity ids are reused once a guest leaves.
        uint32_t peepId{};
        std::vector<EnclosureId> viewedPens;       // sorted, unique
        std::vector<ObjectEntryIndex> seenSpecies; // sorted, unique
        // Pens whose goal ended unreachable, timed out or invalid (D-1512): not offered again this visit.
        std::vector<EnclosureId> gaveUpPens; // sorted, unique
        ObjectEntryIndex favouriteSpecies{ kObjectEntryIndexNull };
        uint8_t favouriteRating{};

        [[nodiscard]] bool hasViewed(EnclosureId pen) const;
        [[nodiscard]] bool hasSeen(ObjectEntryIndex species) const;
        [[nodiscard]] bool hasGivenUp(EnclosureId pen) const;
        // Once either pen list is full it cannot remember another pen, so the guest is offered none: it has seen
        // what it will (D-1512).
        [[nodiscard]] bool isFull() const;
        // Each adds to its sorted list unless it is there already or full.
        void addViewedPen(EnclosureId pen);
        void addSeenSpecies(ObjectEntryIndex species);
        void addGaveUpPen(EnclosureId pen);

        bool operator==(const GuestViewRecord&) const = default;
    };

    /**
     * Every guest's view history, keyed by entity id (D-1505). Ordered map, so saves and iteration
     * are deterministic. A record whose peepId no longer matches the entity is a previous visitor's.
     */
    class GuestViewHistory
    {
    public:
        using Records = std::map<EntityId, GuestViewRecord>;

        GuestViewHistory() = default;
        explicit GuestViewHistory(Records records);

        // Null when the guest has no record, or the record belongs to an earlier guest with this id.
        [[nodiscard]] const GuestViewRecord* find(EntityId guest, uint32_t peepId) const;
        // The guest's record, created (or reset from an earlier guest's) on first use.
        GuestViewRecord& recordFor(EntityId guest, uint32_t peepId);
        // Drops records whose guest has left the park (no such guest, or another peepId).
        void pruneDeparted(GameState_t& gameState);

        [[nodiscard]] const Records& records() const
        {
            return _records;
        }

        bool operator==(const GuestViewHistory&) const = default;

    private:
        Records _records;
    };
} // namespace OpenRCT2::Zoo
