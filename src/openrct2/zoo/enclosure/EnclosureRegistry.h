/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../ZooIdentifiers.h"
#include "EnclosureDetector.h"

#include <optional>
#include <span>
#include <vector>

namespace OpenRCT2::Zoo
{
    // Guest views completed at an enclosure. Follows the enclosure id across recomputes.
    struct EnclosureStats
    {
        uint32_t views{};
        int32_t satisfactionSum{};
        // Guests who chose this pen as their goal, and how many of them viewed it from the goal edge (D-1504).
        uint32_t goalsChosen{};
        uint32_t goalArrivals{};

        bool operator==(const EnclosureStats&) const = default;
    };

    struct Enclosure
    {
        EnclosureId id;
        std::vector<TileCoordsXY> tiles;  // row-major sorted
        std::vector<ViewEdge> viewEdges; // sorted, see ViewEdge
        // Where keepers drop food and animals eat: the view edge closest to the centroid
        // (first in sorted order on a tie). None when no footpath touches the fence.
        std::optional<ViewEdge> feedPoint;
        uint16_t foodStock{}; // rations waiting at the feed point
        EnclosureStats stats;
        // Where keepers go in (RegionResult::gates). Derived on every recompute, not saved.
        std::vector<ViewEdge> gates;
        // M9 (D-1910): the player's breeding switch. Follows the id like the stats; saved from schema 7.
        bool breedingAllowed{ true };
        // M21 (D-3102): what its boundary makes it, and the footpaths inside an aviary. Derived on every recompute, not
        // saved.
        ExhibitKind kind{ ExhibitKind::pen };
        std::vector<TileCoordsXYZ> interiorPaths{};

        bool operator==(const Enclosure&) const = default;
    };

    [[nodiscard]] bool TileInEnclosure(const Enclosure& enclosure, const TileCoordsXY& tile);

    // Something that lives in an enclosure (an animal), as recompute sees it.
    struct Occupant
    {
        EnclosureId enclosure;
        TileCoordsXY tile;
    };

    /**
     * The park's enclosures. Ids are handed out sequentially and never reused within a
     * game. Enclosures only exist while something occupies them (D-102), so recompute
     * is driven by occupants rather than by every fenced region on the map.
     */
    class EnclosureRegistry
    {
    public:
        EnclosureRegistry() = default;
        // Restores a saved registry: `enclosures` sorted by id, `nextId` the next id to try.
        EnclosureRegistry(std::vector<Enclosure> enclosures, uint16_t nextId);

        // Returns the enclosure holding `seed`, creating one if the region around it is
        // enclosed. nullopt when it is not enclosed.
        std::optional<EnclosureId> createForRegion(
            const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options = {});

        /**
         * Re-detects every enclosure from its occupants' tiles (in the given order) and
         * returns each occupant's enclosure afterwards, null when its region is no longer
         * enclosed (unhoused). Identity (D-104): enclosures are visited in id order and
         * each keeps the largest of its regions not already taken, so on a merge the
         * lowest id survives and on a split the largest part keeps the id. Remaining
         * occupied regions get new ids; enclosures left with no region are dissolved.
         */
        std::vector<EnclosureId> recompute(
            const IEnclosureMapView& view, std::span<const Occupant> occupants, const DetectorOptions& options = {});

        // Adds rations to an enclosure's stock (saturating). Ignored for unknown ids.
        void addFood(EnclosureId id, uint16_t rations);
        // Takes one ration; false when the stock is empty or the id is unknown.
        bool consumeFood(EnclosureId id);
        // Counts one completed guest view. Ignored for unknown ids.
        void recordView(EnclosureId id, int16_t satisfaction);
        // Counts a guest choosing the enclosure as its goal, and one arriving at the goal edge (D-1504).
        void recordGoalChosen(EnclosureId id);
        void recordGoalArrival(EnclosureId id);
        // Switches breeding in an enclosure on or off (D-1910). Ignored for unknown ids.
        void setBreedingAllowed(EnclosureId id, bool allowed);

        [[nodiscard]] const Enclosure* get(EnclosureId id) const;
        [[nodiscard]] std::optional<EnclosureId> findByTile(const TileCoordsXY& tile) const;
        // The id the next new enclosure tries first (saved, so ids are never reused after a load).
        [[nodiscard]] uint16_t nextId() const
        {
            return _nextId;
        }
        // Sorted by id.
        [[nodiscard]] const std::vector<Enclosure>& all() const
        {
            return _enclosures;
        }

    private:
        // The null id when all 65535 ids are live.
        EnclosureId allocateId();
        Enclosure* find(EnclosureId id);

        std::vector<Enclosure> _enclosures;
        uint16_t _nextId{};
    };
} // namespace OpenRCT2::Zoo
