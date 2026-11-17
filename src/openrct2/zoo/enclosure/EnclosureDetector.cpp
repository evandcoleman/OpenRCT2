/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EnclosureDetector.h"

#include "../../world/Direction.hpp"

#include <algorithm>
#include <array>
#include <deque>
#include <set>
#include <tuple>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Game direction order: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
        constexpr std::array<TileCoordsXY, kNumOrthogonalDirections> kNeighbourDelta = {
            TileCoordsXY{ -1, 0 },
            TileCoordsXY{ 0, 1 },
            TileCoordsXY{ 1, 0 },
            TileCoordsXY{ 0, -1 },
        };

        TileCoordsXY Neighbour(const TileCoordsXY& tile, Direction direction)
        {
            return tile + kNeighbourDelta[direction];
        }

        bool WallOverlapsBand(const BarrierWall& wall, Direction edge, int32_t bandLow, int32_t bandHigh)
        {
            return wall.edge == edge && wall.baseZ < bandHigh && wall.clearanceZ > bandLow;
        }

        bool AnyWallOnEdge(
            const std::vector<BarrierWall>& walls, Direction edge, int32_t bandLow, int32_t bandHigh, uint8_t minStrength)
        {
            const auto required = std::max(minStrength, kMinAnimalBarrierStrength);
            return std::any_of(walls.begin(), walls.end(), [&](const BarrierWall& wall) {
                return wall.strength >= required && WallOverlapsBand(wall, edge, bandLow, bandHigh);
            });
        }

        // Why a tile cannot be part of an enclosure, or `enclosed` if it can.
        RegionReason TileReason(const IEnclosureMapView& view, const TileCoordsXY& tile)
        {
            if (!view.isValid(tile))
                return RegionReason::leak;
            if (!view.isInPark(tile))
                return RegionReason::outsidePark;
            const auto contents = view.contents(tile);
            if (contents.lowestPathZ.has_value())
                return RegionReason::pathInside;
            if (contents.hasTrack)
                return RegionReason::trackInside;
            if (contents.hasEntrance)
                return RegionReason::entranceInside;
            return RegionReason::enclosed;
        }

        RegionResult NotEnclosed(RegionReason reason)
        {
            return { false, reason, {}, {} };
        }

        bool ViewEdgeLess(const ViewEdge& a, const ViewEdge& b)
        {
            return std::tie(a.pathTile.y, a.pathTile.x, a.pathTile.z, a.edge)
                < std::tie(b.pathTile.y, b.pathTile.x, b.pathTile.z, b.edge);
        }

        std::vector<ViewEdge> CollectViewEdges(
            const IEnclosureMapView& view, const std::set<TileCoordsXY, TileOrder>& region)
        {
            std::vector<ViewEdge> edges;
            for (const auto& tile : region)
            {
                for (Direction d = 0; d < kNumOrthogonalDirections; d++)
                {
                    const auto outside = Neighbour(tile, d);
                    if (region.contains(outside) || !view.isValid(outside))
                        continue;
                    const auto pathZ = view.contents(outside).lowestPathZ;
                    if (!pathZ.has_value())
                        continue;
                    edges.push_back({ TileCoordsXYZ{ outside, *pathZ / kCoordsZStep }, DirectionReverse(d) });
                }
            }
            std::sort(edges.begin(), edges.end(), ViewEdgeLess);
            return edges;
        }
    } // namespace

    bool IsEdgeBlocked(
        const IEnclosureMapView& view, const TileCoordsXY& from, Direction direction, int32_t animalClearance,
        uint8_t minStrength)
    {
        const auto to = Neighbour(from, direction);
        const bool toValid = view.isValid(to);
        const auto surfaceFrom = view.surfaceZ(from);
        const auto surfaceTo = toValid ? view.surfaceZ(to) : surfaceFrom;
        // From the lower surface to clearance above the higher edge top: a wall on a raised
        // edge (a ridge) starts at the edge top, not at the surface.
        const auto edgeTopFrom = view.edgeTopZ(from, direction);
        const auto edgeTopTo = toValid ? view.edgeTopZ(to, DirectionReverse(direction)) : edgeTopFrom;
        const auto bandLow = std::min(surfaceFrom, surfaceTo);
        const auto bandHigh = std::max(edgeTopFrom, edgeTopTo) + animalClearance;

        if (AnyWallOnEdge(view.barriers(from), direction, bandLow, bandHigh, minStrength))
            return true;
        return toValid && AnyWallOnEdge(view.barriers(to), DirectionReverse(direction), bandLow, bandHigh, minStrength);
    }

    RegionResult DetectRegion(const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options)
    {
        if (auto reason = TileReason(view, seed); reason != RegionReason::enclosed)
            return NotEnclosed(reason);

        std::set<TileCoordsXY, TileOrder> region{ seed };
        std::deque<TileCoordsXY> frontier{ seed };
        while (!frontier.empty())
        {
            const auto tile = frontier.front();
            frontier.pop_front();
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            {
                if (IsEdgeBlocked(view, tile, d, options.animalClearance, options.minBarrierStrength))
                    continue;
                const auto next = Neighbour(tile, d);
                if (region.contains(next))
                    continue;
                if (auto reason = TileReason(view, next); reason != RegionReason::enclosed)
                    return NotEnclosed(reason);
                if (region.size() >= options.maxTiles)
                    return NotEnclosed(RegionReason::tooLarge);
                region.insert(next);
                frontier.push_back(next);
            }
        }

        RegionResult result;
        result.enclosed = true;
        result.reason = RegionReason::enclosed;
        result.tiles.assign(region.begin(), region.end());
        result.viewEdges = CollectViewEdges(view, region);
        return result;
    }
} // namespace OpenRCT2::Zoo
