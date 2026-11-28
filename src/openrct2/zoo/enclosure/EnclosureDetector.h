/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "ExhibitKind.h"
#include "IEnclosureMapView.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace OpenRCT2::Zoo
{
    // Height above the ground band a barrier must reach into to stop an animal (2 z steps).
    constexpr int32_t kAnimalClearance = 2 * kCoordsZStep;
    constexpr size_t kDefaultMaxEnclosureTiles = 1024;
    // The weakest barrier that holds any animal; species may need more (HabitatPreferences::barrierStrength).
    constexpr uint8_t kMinAnimalBarrierStrength = 1;
    // A keeper steps through a gate only onto ground within this height of the path (world z).
    constexpr int32_t kGateMaxStep = 2 * kCoordsZStep;

    // M26 (D-3737): which moat edges close a region that walls alone do not.
    enum class MoatMode : uint8_t
    {
        off,          // walls only
        blockAll,     // dry and water moats both hold (the default: a walker is held by either)
        blockDryOnly, // a swimmer crosses water moats (D-3738)
    };

    struct DetectorOptions
    {
        size_t maxTiles = kDefaultMaxEnclosureTiles;
        int32_t animalClearance = kAnimalClearance;
        // Walls weaker than this are open edges (D-1406).
        uint8_t minBarrierStrength = kMinAnimalBarrierStrength;
        // false: only walls bound the region (a keeper's fence ring, D-1414). Paths, track, entrances,
        // unowned land and size do not end it; only reaching the map edge (a leak) does.
        bool requireEmptyTiles = true;
        // M21: footpaths may run inside the region (a walk-through aviary, D-3108). They are kept only when every
        // boundary edge is net; for any other kind the region is still pathInside, so pens are unchanged. Only a
        // region that needs empty tiles cares (a keeper's ring ignores paths anyway).
        bool allowGuestPaths = true;
        // M26: only a region that needs empty tiles cares (a keeper's ring is bounded by walls alone).
        MoatMode moats = MoatMode::blockAll;
    };

    enum class RegionReason : uint8_t
    {
        enclosed,
        leak,           // reached the map edge through an open edge
        outsidePark,    // reached land the park does not own
        pathInside,     // a footpath is inside the region
        trackInside,    // ride track is inside the region
        entranceInside, // a ride or park entrance is inside the region
        tooLarge,       // more than DetectorOptions::maxTiles tiles
    };

    /**
     * A footpath tile outside an enclosure, and the edge of that path tile that faces
     * an enclosure tile across a barrier. Guests view from here; keepers feed from here.
     */
    struct ViewEdge
    {
        TileCoordsXYZ pathTile;
        Direction edge{};

        constexpr bool operator==(const ViewEdge&) const = default;
    };

    struct RegionResult
    {
        bool enclosed{};
        RegionReason reason{ RegionReason::enclosed };
        std::vector<TileCoordsXY> tiles;  // row-major sorted (y, then x); empty unless enclosed
        std::vector<ViewEdge> viewEdges; // sorted (y, x, z, edge); empty unless enclosed
        // View edges whose walls are all doors, with the path within kGateMaxStep of the ground
        // inside: where keepers go in (D-1407). Same order as viewEdges.
        std::vector<ViewEdge> gates;
        // M21 (D-3102): what sort of exhibit the boundary makes it. Derived with the region, never saved.
        ExhibitKind kind{ ExhibitKind::pen };
        // Footpaths inside an aviary (DetectorOptions::allowGuestPaths), sorted (y, x, z); empty otherwise.
        std::vector<TileCoordsXYZ> interiorPaths{};

        bool operator==(const RegionResult&) const = default;
    };

    // Row-major tile order used for every sorted tile list in the zoo.
    struct TileOrder
    {
        bool operator()(const TileCoordsXY& a, const TileCoordsXY& b) const
        {
            return a.y != b.y ? a.y < b.y : a.x < b.x;
        }
    };

    /**
     * True if a barrier wall stands on the edge between `from` and its neighbour in
     * `direction`, on either tile's side of that edge, overlapping the ground band
     * [min(surface from, surface to), max(...) + animalClearance), with at least `minStrength`.
     */
    bool IsEdgeBlocked(
        const IEnclosureMapView& view, const TileCoordsXY& from, Direction direction,
        int32_t animalClearance = kAnimalClearance, uint8_t minStrength = kMinAnimalBarrierStrength);

    /**
     * The barrier walls on the edge between `from` and its neighbour in `direction`, from either tile's side, standing in
     * the same ground band and at least as strong as `minStrength` as IsEdgeBlocked counts. `from`'s side comes first.
     */
    [[nodiscard]] std::vector<BarrierWall> BarriersOnEdge(
        const IEnclosureMapView& view, const TileCoordsXY& from, Direction direction,
        int32_t animalClearance = kAnimalClearance, uint8_t minStrength = kMinAnimalBarrierStrength);

    /**
     * Flood-fills from `seed` across unblocked edges. The region is enclosed only if
     * the fill stays on park land, never reaches the map edge, holds no path, track or
     * entrance, and has at most maxTiles tiles. Pure: depends only on the view.
     */
    RegionResult DetectRegion(const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options = {});

    /**
     * True when four straight lines from `seed` prove no region contains it, without flooding; false means undecided
     * (DetectRegion has the answer). Never true for a tile DetectRegion would enclose.
     */
    [[nodiscard]] bool ProvablyOpen(const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options = {});
} // namespace OpenRCT2::Zoo
