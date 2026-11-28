/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../world/Location.hpp"
#include "BarrierClass.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace OpenRCT2::Zoo
{
    // A wall that can hold animals in. Heights are world z units. `strength` is the wall object's
    // barrierStrength: it holds species whose requirement is at most that (D-1406).
    struct BarrierWall
    {
        Direction edge{};
        int32_t baseZ{};
        int32_t clearanceZ{};
        uint8_t strength{ 1 };
        bool isDoor{}; // a gate: keepers may pass it (D-1407)
        BarrierClass barrierClass{ BarrierClass::fence };
        bool isEncounterKiosk{}; // M23 (D-3302): the wall object carries the "encounter" tag, an encounter hatch
    };

    // What occupies a tile, as far as enclosure detection cares.
    struct TileContents
    {
        std::optional<int32_t> lowestPathZ; // world z of the lowest footpath, if any
        bool hasTrack{};   // ride track below the pen's clearance: inside the pen (D-2805)
        bool hasFooting{}; // a support of overhead track stands here: animals walk around it (D-2804)
        // Overhead track has a footing on this tile (the pylon grid, D-2826), whether or not the pens' registry currently
        // keeps its support. Build rules read it (M19): nothing is placed where a pylon stands or may stand.
        bool onFooting{};
        CoordsXY footingAnchor{ kCoordsXYHalfTile, kCoordsXYHalfTile }; // where that support stands, from the tile's origin
        bool hasEntrance{};
        bool hasLargeScenery{};
        int32_t waterDepth{}; // world z of water above the surface; 0 when dry
        bool hasTrough{};     // D-3595: a water trough (full-tile scenery) stands here; animals and keepers walk round it
    };

    // Whether ride track keeps animals off a tile: track too low to pass under, or a support standing on it (M18).
    [[nodiscard]] constexpr bool TrackBlocksAnimals(const TileContents& contents)
    {
        return contents.hasTrack || contents.hasFooting;
    }

    /**
     * Read-only view of the map for the enclosure detector. The detector is a pure
     * function of this view, so tests drive it with a fake grid and the game drives it
     * with EnclosureMapView over the tile elements. Which walls count as barriers is
     * the view's decision.
     */
    class IEnclosureMapView
    {
    public:
        virtual ~IEnclosureMapView() = default;

        // Inside the playable map (not off the map or on its border ring).
        [[nodiscard]] virtual bool isValid(const TileCoordsXY& tile) const = 0;
        // Owned by the park.
        [[nodiscard]] virtual bool isInPark(const TileCoordsXY& tile) const = 0;
        // World z of the surface. Only called for valid tiles.
        [[nodiscard]] virtual int32_t surfaceZ(const TileCoordsXY& tile) const = 0;
        // World z of the lowest point of the tile's edge in `direction`: the surface, or one land step up where both corners
        // of the edge are raised. Valid tiles only. The moat rule compares edges (M26, D-3736).
        [[nodiscard]] virtual int32_t edgeLowZ(const TileCoordsXY& tile, Direction direction) const = 0;
        // World z of the highest point of the tile's edge in `direction` (its surface plus the
        // slope: +16 for a raised or sloped edge, +32 at a steep corner). Valid tiles only.
        [[nodiscard]] virtual int32_t edgeTopZ(const TileCoordsXY& tile, Direction direction) const = 0;
        [[nodiscard]] virtual TileContents contents(const TileCoordsXY& tile) const = 0;
        // The lowest ride-track underside that passes over a pen tile without being inside it (PenClearanceZ). The one
        // comparison the enclosure break and the build refusal share (M19, D-2901).
        [[nodiscard]] virtual int32_t trackClearanceZ(const TileCoordsXY& tile) const = 0;
        // Walls with a barrier strength of at least 1 on the tile.
        [[nodiscard]] virtual std::vector<BarrierWall> barriers(const TileCoordsXY& tile) const = 0;
    };
} // namespace OpenRCT2::Zoo
