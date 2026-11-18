/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "RecaptureRoute.h"

#include "../entity/EscapeTerrain.h"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <unordered_map>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr TileCoordsXY kStep[kNumOrthogonalDirections] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };

        int32_t Key(const TileCoordsXY& tile)
        {
            return (tile.y << 16) | (tile.x & 0xFFFF);
        }

        bool WithinRadius(const TileCoordsXY& from, const TileCoordsXY& tile)
        {
            return std::abs(tile.x - from.x) <= kRecaptureRadiusTiles && std::abs(tile.y - from.y) <= kRecaptureRadiusTiles;
        }

        std::vector<TileCoordsXY> Unwind(
            const std::unordered_map<int32_t, TileCoordsXY>& cameFrom, const TileCoordsXY& from, TileCoordsXY tile)
        {
            std::vector<TileCoordsXY> route;
            while (tile != from)
            {
                route.push_back(tile);
                tile = cameFrom.at(Key(tile));
            }
            std::reverse(route.begin(), route.end());
            return route;
        }
    } // namespace

    std::optional<std::vector<TileCoordsXY>> RouteToNearest(
        const IEnclosureMapView& map, const TileCoordsXY& from, const std::function<bool(const TileCoordsXY&)>& isGoal,
        uint8_t barrierStrength)
    {
        if (!map.isValid(from))
            return std::nullopt;
        std::deque<TileCoordsXY> frontier{ from };
        std::unordered_map<int32_t, TileCoordsXY> cameFrom{ { Key(from), from } };
        while (!frontier.empty())
        {
            const auto tile = frontier.front();
            frontier.pop_front();
            if (isGoal(tile))
                return Unwind(cameFrom, from, tile);
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            {
                const auto next = tile + kStep[d];
                if (!WithinRadius(from, next) || cameFrom.contains(Key(next)))
                    continue;
                if (!CanEscapeeStep(map, tile, next, d, barrierStrength))
                    continue;
                cameFrom.emplace(Key(next), tile);
                frontier.push_back(next);
            }
        }
        return std::nullopt;
    }

    std::optional<std::vector<TileCoordsXY>> RecaptureRoute(
        const IEnclosureMapView& map, const TileCoordsXY& from, const TileCoordsXY& to, uint8_t barrierStrength)
    {
        if (!WithinRadius(from, to))
            return std::nullopt;
        return RouteToNearest(map, from, [&to](const TileCoordsXY& tile) { return tile == to; }, barrierStrength);
    }

    std::optional<HomePen> FindHomePen(
        const IEnclosureMapView& map, const TileCoordsXY& homeTile, uint8_t barrierStrength, const TileCoordsXY& animalTile)
    {
        constexpr size_t kMinHomeTiles = 2;
        auto region = DetectRegion(map, homeTile, DetectorOptions{ .minBarrierStrength = barrierStrength });
        if (!region.enclosed || region.tiles.size() < kMinHomeTiles)
            return std::nullopt;
        for (const auto& gate : region.gates)
        {
            const TileCoordsXY pathTile{ gate.pathTile.x, gate.pathTile.y };
            if (RecaptureRoute(map, animalTile, pathTile, kMinAnimalBarrierStrength).has_value())
                return HomePen{ gate, std::move(region.tiles) };
        }
        return std::nullopt;
    }
} // namespace OpenRCT2::Zoo
