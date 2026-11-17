/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EnclosureRegistry.h"

#include <algorithm>
#include <map>

namespace OpenRCT2::Zoo
{
    namespace
    {
        struct Region
        {
            RegionResult detected;
            std::vector<size_t> occupants;        // indices into the occupant list
            std::vector<EnclosureId> previousIds; // ids those occupants had, sorted, unique
            EnclosureId assigned = EnclosureId::GetNull();
        };

        bool Contains(const RegionResult& region, const TileCoordsXY& tile)
        {
            return std::binary_search(region.tiles.begin(), region.tiles.end(), tile, TileOrder{});
        }

        // Detects one region per distinct enclosed area holding an occupant, in occupant
        // order. Occupants whose region is open are left out (unhoused).
        std::vector<Region> DetectOccupiedRegions(
            const IEnclosureMapView& view, std::span<const Occupant> occupants, const DetectorOptions& options)
        {
            std::vector<Region> regions;
            for (size_t i = 0; i < occupants.size(); i++)
            {
                const auto& occupant = occupants[i];
                auto existing = std::find_if(regions.begin(), regions.end(), [&](const Region& region) {
                    return Contains(region.detected, occupant.tile);
                });
                if (existing == regions.end())
                {
                    auto detected = DetectRegion(view, occupant.tile, options);
                    if (!detected.enclosed)
                        continue;
                    regions.push_back({ std::move(detected), {}, {} });
                    existing = std::prev(regions.end());
                }
                existing->occupants.push_back(i);
                if (!occupant.enclosure.IsNull())
                    existing->previousIds.push_back(occupant.enclosure);
            }
            for (auto& region : regions)
            {
                std::sort(region.previousIds.begin(), region.previousIds.end());
                region.previousIds.erase(
                    std::unique(region.previousIds.begin(), region.previousIds.end()), region.previousIds.end());
            }
            return regions;
        }

        // Largest unassigned region holding an occupant of `id`; ties go to the earlier region.
        Region* PreferredRegion(std::vector<Region>& regions, EnclosureId id)
        {
            Region* best = nullptr;
            for (auto& region : regions)
            {
                if (!region.assigned.IsNull()
                    || !std::binary_search(region.previousIds.begin(), region.previousIds.end(), id))
                    continue;
                if (best == nullptr || region.detected.tiles.size() > best->detected.tiles.size())
                    best = &region;
            }
            return best;
        }
    } // namespace

    EnclosureId EnclosureRegistry::allocateId()
    {
        return EnclosureId::FromUnderlying(_nextId++);
    }

    std::optional<EnclosureId> EnclosureRegistry::createForRegion(
        const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options)
    {
        if (auto existing = findByTile(seed))
            return existing;
        auto detected = DetectRegion(view, seed, options);
        if (!detected.enclosed)
            return std::nullopt;
        const auto id = allocateId();
        _enclosures.push_back({ id, std::move(detected.tiles), std::move(detected.viewEdges) });
        return id;
    }

    std::vector<EnclosureId> EnclosureRegistry::recompute(
        const IEnclosureMapView& view, std::span<const Occupant> occupants, const DetectorOptions& options)
    {
        auto regions = DetectOccupiedRegions(view, occupants, options);

        // Existing enclosures, lowest id first, each claim their largest free region.
        for (const auto& enclosure : _enclosures)
        {
            if (auto* region = PreferredRegion(regions, enclosure.id))
                region->assigned = enclosure.id;
        }
        // Occupied regions nobody claimed (the smaller side of a split) become new enclosures.
        for (auto& region : regions)
        {
            if (region.assigned.IsNull())
                region.assigned = allocateId();
        }

        std::vector<Enclosure> next;
        std::vector<EnclosureId> assignments(occupants.size(), EnclosureId::GetNull());
        for (auto& region : regions)
        {
            for (auto index : region.occupants)
                assignments[index] = region.assigned;
            next.push_back({ region.assigned, std::move(region.detected.tiles), std::move(region.detected.viewEdges) });
        }
        std::sort(next.begin(), next.end(), [](const Enclosure& a, const Enclosure& b) { return a.id < b.id; });
        _enclosures = std::move(next);
        return assignments;
    }

    const Enclosure* EnclosureRegistry::get(EnclosureId id) const
    {
        auto it = std::find_if(_enclosures.begin(), _enclosures.end(), [id](const Enclosure& e) { return e.id == id; });
        return it == _enclosures.end() ? nullptr : &*it;
    }

    std::optional<EnclosureId> EnclosureRegistry::findByTile(const TileCoordsXY& tile) const
    {
        for (const auto& enclosure : _enclosures)
        {
            if (std::binary_search(enclosure.tiles.begin(), enclosure.tiles.end(), tile, TileOrder{}))
                return enclosure.id;
        }
        return std::nullopt;
    }
} // namespace OpenRCT2::Zoo
