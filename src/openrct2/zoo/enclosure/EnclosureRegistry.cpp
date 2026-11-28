/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EnclosureRegistry.h"

#include "../../world/Map.h"

#include <algorithm>
#include <limits>
#include <map>
#include <utility>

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

        uint16_t SaturatingAdd(uint16_t a, uint16_t b)
        {
            const auto sum = static_cast<uint32_t>(a) + b;
            return static_cast<uint16_t>(std::min<uint32_t>(sum, std::numeric_limits<uint16_t>::max()));
        }

        // The view edge whose path tile is closest to the region's centroid; ties go to the
        // first edge in sorted order. Integer maths (scaled by the tile count) so it is exact.
        std::optional<ViewEdge> ChooseFeedPoint(const std::vector<TileCoordsXY>& tiles, const std::vector<ViewEdge>& edges)
        {
            if (tiles.empty() || edges.empty())
                return std::nullopt;
            const auto n = static_cast<int64_t>(tiles.size());
            int64_t sumX = 0;
            int64_t sumY = 0;
            for (const auto& tile : tiles)
            {
                sumX += tile.x;
                sumY += tile.y;
            }
            const auto distance = [&](const ViewEdge& edge) {
                const auto dx = n * edge.pathTile.x - sumX;
                const auto dy = n * edge.pathTile.y - sumY;
                return dx * dx + dy * dy;
            };
            // min_element keeps the first of equal elements.
            return *std::min_element(
                edges.begin(), edges.end(), [&](const ViewEdge& a, const ViewEdge& b) { return distance(a) < distance(b); });
        }

        Enclosure MakeEnclosure(
            EnclosureId id, RegionResult&& detected, uint16_t foodStock, EnclosureStats stats = {}, bool breedingAllowed = true)
        {
            // Keepers feed from beside the fence, not across a moat (D-3740): only an edge facing a pen tile counts.
            std::vector<ViewEdge> besideTheFence;
            for (const auto& edge : detected.viewEdges)
            {
                const TileCoordsXY facing = TileCoordsXY{ edge.pathTile.x, edge.pathTile.y } + TileCoordsXY{ CoordsDirectionDelta[edge.edge] };
                if (std::binary_search(detected.tiles.begin(), detected.tiles.end(), facing, TileOrder{}))
                    besideTheFence.push_back(edge);
            }
            auto feedPoint = ChooseFeedPoint(detected.tiles, besideTheFence);
            return { id,       std::move(detected.tiles), std::move(detected.viewEdges), feedPoint,
                     foodStock, stats,                     std::move(detected.gates), breedingAllowed,
                     detected.kind, std::move(detected.interiorPaths) };
        }

        void CarryOverAbsorbedFood(
            const std::vector<Enclosure>& previous, const std::vector<Region>& regions, std::vector<Enclosure>& next)
        {
            // An enclosure that kept no region of its own (absorbed in a merge) hands its stock
            // to the first region its occupants now live in. Dissolved enclosures lose theirs.
            for (const auto& old : previous)
            {
                if (old.foodStock == 0)
                    continue;
                const auto kept = std::any_of(
                    regions.begin(), regions.end(), [&](const Region& r) { return r.assigned == old.id; });
                if (kept)
                    continue;
                const auto heir = std::find_if(regions.begin(), regions.end(), [&](const Region& r) {
                    return std::binary_search(r.previousIds.begin(), r.previousIds.end(), old.id);
                });
                if (heir == regions.end())
                    continue;
                auto target = std::find_if(
                    next.begin(), next.end(), [&](const Enclosure& e) { return e.id == heir->assigned; });
                if (target == next.end()) // the heir got no id (allocateId gave up)
                    continue;
                target->foodStock = SaturatingAdd(target->foodStock, old.foodStock);
            }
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

    bool TileInEnclosure(const Enclosure& enclosure, const TileCoordsXY& tile)
    {
        return std::binary_search(enclosure.tiles.begin(), enclosure.tiles.end(), tile, TileOrder{});
    }

    EnclosureRegistry::EnclosureRegistry(std::vector<Enclosure> enclosures, uint16_t nextId)
        : _enclosures(std::move(enclosures))
        , _nextId(nextId)
    {
    }

    EnclosureId EnclosureRegistry::allocateId()
    {
        // The 16-bit counter wraps: skip the null id and ids still in use. A valid park has at
        // most kMaxAnimalsInPark live enclosures, so a free id is found; one full lap without one
        // (only reachable through corrupt data) gives up with the null id.
        constexpr uint32_t kIdSpace = std::numeric_limits<uint16_t>::max() + 1u;
        for (uint32_t attempt = 0; attempt < kIdSpace; attempt++)
        {
            const auto id = EnclosureId::FromUnderlying(_nextId++);
            if (!id.IsNull() && get(id) == nullptr)
                return id;
        }
        return EnclosureId::GetNull();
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
        if (id.IsNull())
            return std::nullopt;
        // After the counter wraps a new id can be lower than live ones: insert in id order.
        auto at = std::lower_bound(
            _enclosures.begin(), _enclosures.end(), id, [](const Enclosure& e, EnclosureId key) { return e.id < key; });
        _enclosures.insert(at, MakeEnclosure(id, std::move(detected), 0));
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
            if (region.assigned.IsNull()) // no id was free: its occupants stay unhoused
                continue;
            for (auto index : region.occupants)
                assignments[index] = region.assigned;
            const auto* previous = get(region.assigned);
            next.push_back(MakeEnclosure(
                region.assigned, std::move(region.detected), previous ? previous->foodStock : 0,
                previous ? previous->stats : EnclosureStats{}, previous ? previous->breedingAllowed : true));
        }
        CarryOverAbsorbedFood(_enclosures, regions, next);
        std::sort(next.begin(), next.end(), [](const Enclosure& a, const Enclosure& b) { return a.id < b.id; });
        _enclosures = std::move(next);
        return assignments;
    }

    void EnclosureRegistry::addFood(EnclosureId id, uint16_t rations)
    {
        if (auto* enclosure = find(id))
            enclosure->foodStock = SaturatingAdd(enclosure->foodStock, rations);
    }

    void EnclosureRegistry::recordGoalChosen(EnclosureId id)
    {
        if (auto* enclosure = find(id))
            enclosure->stats.goalsChosen++;
    }

    void EnclosureRegistry::recordGoalArrival(EnclosureId id)
    {
        if (auto* enclosure = find(id))
            enclosure->stats.goalArrivals++;
    }

    void EnclosureRegistry::recordView(EnclosureId id, int16_t satisfaction)
    {
        if (auto* enclosure = find(id))
        {
            enclosure->stats.views++;
            enclosure->stats.satisfactionSum += satisfaction;
        }
    }

    void EnclosureRegistry::setBreedingAllowed(EnclosureId id, bool allowed)
    {
        if (auto* enclosure = find(id))
            enclosure->breedingAllowed = allowed;
    }

    bool EnclosureRegistry::consumeFood(EnclosureId id)
    {
        auto* enclosure = find(id);
        if (enclosure == nullptr || enclosure->foodStock == 0)
            return false;
        enclosure->foodStock--;
        return true;
    }

    Enclosure* EnclosureRegistry::find(EnclosureId id)
    {
        return const_cast<Enclosure*>(std::as_const(*this).get(id));
    }

    const Enclosure* EnclosureRegistry::get(EnclosureId id) const
    {
        // _enclosures is kept sorted by id.
        auto it = std::lower_bound(
            _enclosures.begin(), _enclosures.end(), id, [](const Enclosure& e, EnclosureId key) { return e.id < key; });
        return it != _enclosures.end() && it->id == id ? &*it : nullptr;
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
