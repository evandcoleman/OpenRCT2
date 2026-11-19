/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M18 permanent invariant (D-2804, D-2805): an animal never stands where a support pylon is painted, under track too
// low to clear it, or on a station. Ground truth is the map's own elements and the recorded paint calls, never the
// animal's step check.

#include "AnimalMotionTrace.h"
#include "SupportPaintCapture.h"

#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/world/tile_element/TrackElement.h>

#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace OpenRCT2::ZooTest
{
    // Track whose underside is less than this above the ground is in the way of the tallest species (32 high).
    constexpr int32_t kLowTrackHeadroom = 32;

    // The tiles of a rectangle an animal must never stand on, and why.
    struct TrackTileMap
    {
        SupportBases pylons;                            // a support image is painted here
        std::set<std::pair<int32_t, int32_t>> lowTrack; // track below kLowTrackHeadroom
        std::set<std::pair<int32_t, int32_t>> stations; // a station platform
    };

    inline TrackTileMap CaptureTrackTiles(const TileCoordsXY& from, const TileCoordsXY& to)
    {
        TrackTileMap map;
        map.pylons = CaptureSupportBases(from, to);
        for (int32_t y = from.y; y <= to.y; y++)
        {
            for (int32_t x = from.x; x <= to.x; x++)
            {
                const TileCoordsXY tile{ x, y };
                const auto* surface = MapGetSurfaceElementAt(tile);
                const auto ground = surface == nullptr ? 0 : surface->getBaseZ();
                for (const auto* track : TileElementsView<TrackElement>(tile))
                {
                    if (track->isStation())
                        map.stations.insert({ x, y });
                    if (track->getBaseZ() < ground + kLowTrackHeadroom)
                        map.lowTrack.insert({ x, y });
                }
            }
        }
        return map;
    }

    // Every visible sample standing on a tile of `map`, as "tick N on x,y: why".
    inline std::vector<std::string> TrackTileViolations(const AnimalMotionTrace& trace, const TrackTileMap& map)
    {
        std::vector<std::string> violations;
        for (const auto& sample : trace)
        {
            if (!sample.visible)
                continue;
            const TileCoordsXY tile{ CoordsXY{ sample.position.x, sample.position.y } };
            const std::pair<int32_t, int32_t> key{ tile.x, tile.y };
            const char* why = map.pylons.contains(key) ? "support pylon"
                : map.lowTrack.contains(key)           ? "low track"
                : map.stations.contains(key)           ? "station"
                                                       : nullptr;
            if (why != nullptr)
                violations.push_back(
                    "tick " + std::to_string(sample.tick) + " on " + std::to_string(tile.x) + "," + std::to_string(tile.y)
                    + ": " + why);
        }
        return violations;
    }

    // D-2827: on a tile where a support is painted, an animal keeps clear of it: at least the support's painted
    // footprint (half-extent of its bounding boxes) plus half the animal's body from the boxes' centre. Every visible
    // sample too close, as "tick N on x,y: d units from the pylon at ax,ay, needs r".
    inline std::vector<std::string> FootingClearanceViolations(
        const AnimalMotionTrace& trace, const SupportAnchors& anchors, int32_t bodyHalfWidth)
    {
        std::vector<std::string> violations;
        for (const auto& sample : trace)
        {
            if (!sample.visible)
                continue;
            const TileCoordsXY tile{ CoordsXY{ sample.position.x, sample.position.y } };
            const auto it = anchors.find({ tile.x, tile.y });
            if (it == anchors.end())
                continue;
            const auto& anchor = it->second;
            const auto dx = sample.position.x - anchor.position.x;
            const auto dy = sample.position.y - anchor.position.y;
            const auto needed = anchor.halfExtent + bodyHalfWidth;
            if (dx * dx + dy * dy < needed * needed)
                violations.push_back(
                    "tick " + std::to_string(sample.tick) + " on " + std::to_string(tile.x) + "," + std::to_string(tile.y)
                    + ": " + std::to_string(static_cast<int32_t>(std::sqrt(dx * dx + dy * dy))) + " units from the pylon at "
                    + std::to_string(anchor.position.x) + "," + std::to_string(anchor.position.y) + ", needs "
                    + std::to_string(needed));
        }
        return violations;
    }
} // namespace OpenRCT2::ZooTest
