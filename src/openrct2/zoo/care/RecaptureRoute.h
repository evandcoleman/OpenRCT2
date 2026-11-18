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
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/IEnclosureMapView.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace OpenRCT2::Zoo
{
    // How far (in tiles, on either axis) a recapture route may stray from where it starts (M11).
    constexpr int32_t kRecaptureRadiusTiles = 64;

    /**
     * Pure routes for recapturing an escaped animal (M11, D-2111). A route is a breadth-first search over the
     * map under the escapee's step rules (CanEscapeeStep, D-1012): walls of at least `barrierStrength`, deep water,
     * cliffs, track, entrances and large scenery block it. It never strays more than kRecaptureRadiusTiles from
     * its start. The tiles run from the first step to the goal (the start is left out; empty when the start is the
     * goal). Neighbours are tried in direction order, so the route is deterministic.
     */
    [[nodiscard]] std::optional<std::vector<TileCoordsXY>> RouteToNearest(
        const IEnclosureMapView& map, const TileCoordsXY& from, const std::function<bool(const TileCoordsXY&)>& isGoal,
        uint8_t barrierStrength);
    [[nodiscard]] std::optional<std::vector<TileCoordsXY>> RecaptureRoute(
        const IEnclosureMapView& map, const TileCoordsXY& from, const TileCoordsXY& to, uint8_t barrierStrength);

    // An escapee's home: the closed region round its home tile, and the gate it goes in by.
    struct HomePen
    {
        ViewEdge gate;
        std::vector<TileCoordsXY> tiles; // row-major
    };

    /**
     * The home pen of an animal standing on `animalTile` (D-2111): the region round `homeTile` must be closed at
     * the species' `barrierStrength`, hold at least two tiles (one to lead the animal onto past the gate) and have
     * a gate whose path tile the animal can reach (RecaptureRoute, every wall blocking). The first such gate in
     * the region's order. nullopt when the pen is open, gateless or out of reach.
     */
    [[nodiscard]] std::optional<HomePen> FindHomePen(
        const IEnclosureMapView& map, const TileCoordsXY& homeTile, uint8_t barrierStrength, const TileCoordsXY& animalTile);
} // namespace OpenRCT2::Zoo
