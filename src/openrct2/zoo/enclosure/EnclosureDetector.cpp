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

        struct EdgeBand
        {
            int32_t low{};
            int32_t high{};
        };

        // From the lower surface to clearance above the higher edge top: a wall on a raised
        // edge (a ridge) starts at the edge top, not at the surface.
        EdgeBand BandOf(const IEnclosureMapView& view, const TileCoordsXY& from, Direction direction, int32_t clearance)
        {
            const auto to = Neighbour(from, direction);
            const bool toValid = view.isValid(to);
            const auto surfaceFrom = view.surfaceZ(from);
            const auto surfaceTo = toValid ? view.surfaceZ(to) : surfaceFrom;
            const auto edgeTopFrom = view.edgeTopZ(from, direction);
            const auto edgeTopTo = toValid ? view.edgeTopZ(to, DirectionReverse(direction)) : edgeTopFrom;
            return { std::min(surfaceFrom, surfaceTo), std::max(edgeTopFrom, edgeTopTo) + clearance };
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
        RegionReason TileReason(const IEnclosureMapView& view, const TileCoordsXY& tile, bool allowPaths = false)
        {
            if (!view.isValid(tile))
                return RegionReason::leak;
            if (!view.isInPark(tile))
                return RegionReason::outsidePark;
            const auto contents = view.contents(tile);
            if (contents.lowestPathZ.has_value() && !allowPaths)
                return RegionReason::pathInside;
            if (contents.hasTrack)
                return RegionReason::trackInside;
            if (contents.hasEntrance)
                return RegionReason::entranceInside;
            return RegionReason::enclosed;
        }

        // The class of every perimeter edge: each region tile's side whose neighbour is outside the region, reduced over
        // the barrier walls standing on it (either tile's side) in the ground band. Tile order, then direction.
        std::vector<BarrierClass> PerimeterClasses(
            const IEnclosureMapView& view, const std::set<TileCoordsXY, TileOrder>& region, const DetectorOptions& options)
        {
            const auto required = std::max(options.minBarrierStrength, kMinAnimalBarrierStrength);
            std::vector<BarrierClass> perimeter;
            for (const auto& tile : region)
            {
                for (Direction d = 0; d < kNumOrthogonalDirections; d++)
                {
                    const auto outside = Neighbour(tile, d);
                    if (region.contains(outside))
                        continue;
                    const auto band = BandOf(view, tile, d, options.animalClearance);
                    std::vector<BarrierClass> classes;
                    const auto gather = [&](const TileCoordsXY& at, Direction edge) {
                        for (const auto& wall : view.barriers(at))
                            if (wall.strength >= required && WallOverlapsBand(wall, edge, band.low, band.high))
                                classes.push_back(wall.barrierClass);
                    };
                    gather(tile, d);
                    if (view.isValid(outside))
                        gather(outside, DirectionReverse(d));
                    perimeter.push_back(EdgeClass(classes));
                }
            }
            return perimeter;
        }

        std::vector<TileCoordsXYZ> CollectInteriorPaths(const IEnclosureMapView& view, const std::set<TileCoordsXY, TileOrder>& region)
        {
            std::vector<TileCoordsXYZ> paths;
            for (const auto& tile : region)
                if (const auto z = view.contents(tile).lowestPathZ; z.has_value())
                    paths.push_back({ tile, *z / kCoordsZStep });
            return paths;
        }

        RegionResult NotEnclosed(RegionReason reason)
        {
            RegionResult result;
            result.reason = reason;
            return result;
        }

        // Every wall on the edge between `from` and its neighbour that stands in the band is a door,
        // and there is at least one.
        bool IsDoorOnlyEdge(const IEnclosureMapView& view, const TileCoordsXY& from, Direction direction)
        {
            const auto band = BandOf(view, from, direction, kAnimalClearance);
            bool anyDoor = false;
            const auto check = [&](const TileCoordsXY& tile, Direction edge) {
                for (const auto& wall : view.barriers(tile))
                {
                    if (!WallOverlapsBand(wall, edge, band.low, band.high))
                        continue;
                    if (!wall.isDoor)
                        return false;
                    anyDoor = true;
                }
                return true;
            };
            return check(from, direction) && check(Neighbour(from, direction), DirectionReverse(direction)) && anyDoor;
        }

        std::vector<ViewEdge> CollectGates(const IEnclosureMapView& view, const std::vector<ViewEdge>& viewEdges)
        {
            std::vector<ViewEdge> gates;
            for (const auto& edge : viewEdges)
            {
                const TileCoordsXY pathTile{ edge.pathTile.x, edge.pathTile.y };
                const auto inside = Neighbour(pathTile, edge.edge);
                const auto rise = std::abs(edge.pathTile.z * kCoordsZStep - view.surfaceZ(inside));
                if (rise <= kGateMaxStep && IsDoorOnlyEdge(view, pathTile, edge.edge))
                    gates.push_back(edge);
            }
            return gates;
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
        const auto band = BandOf(view, from, direction, animalClearance);
        if (AnyWallOnEdge(view.barriers(from), direction, band.low, band.high, minStrength))
            return true;
        return view.isValid(to) && AnyWallOnEdge(view.barriers(to), DirectionReverse(direction), band.low, band.high, minStrength);
    }

    std::vector<BarrierWall> BarriersOnEdge(
        const IEnclosureMapView& view, const TileCoordsXY& from, Direction direction, int32_t animalClearance,
        uint8_t minStrength)
    {
        const auto to = Neighbour(from, direction);
        const auto band = BandOf(view, from, direction, animalClearance);
        const auto required = std::max(minStrength, kMinAnimalBarrierStrength);
        std::vector<BarrierWall> found;
        const auto gather = [&](const TileCoordsXY& tile, Direction edge) {
            for (const auto& wall : view.barriers(tile))
                if (wall.strength >= required && WallOverlapsBand(wall, edge, band.low, band.high))
                    found.push_back(wall);
        };
        gather(from, direction);
        if (view.isValid(to))
            gather(to, DirectionReverse(direction));
        return found;
    }

    // A region closed under unblocked edges would have to hold every tile a straight line from the seed walks across
    // before its first blocked edge, so a line that reaches a tile the detector rejects (the map edge, unowned land,
    // a path, ...) proves the flood would end in a rejection too. Four lines cost a fraction of the flood.
    bool ProvablyOpen(const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options)
    {
        if (options.requireEmptyTiles && TileReason(view, seed) != RegionReason::enclosed)
            return true;
        for (Direction d = 0; d < kNumOrthogonalDirections; d++)
        {
            for (auto tile = seed; !IsEdgeBlocked(view, tile, d, options.animalClearance, options.minBarrierStrength);)
            {
                tile = Neighbour(tile, d);
                const auto reason = options.requireEmptyTiles ? TileReason(view, tile)
                                                              : (view.isValid(tile) ? RegionReason::enclosed : RegionReason::leak);
                if (reason != RegionReason::enclosed)
                    return true;
            }
        }
        return false;
    }

    namespace
    {
        RegionResult Flood(const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options, bool allowPaths);
    }

    RegionResult DetectRegion(const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options)
    {
        auto result = Flood(view, seed, options, false);
        // A path inside is fine in one case only (D-3108): the region turns out to be an aviary. Every other outcome is
        // the answer the pen detector always gave, byte for byte.
        if (result.reason != RegionReason::pathInside || !options.allowGuestPaths || !options.requireEmptyTiles)
            return result;
        auto withPaths = Flood(view, seed, options, true);
        return withPaths.enclosed && withPaths.kind == ExhibitKind::aviary ? withPaths : result;
    }

    namespace
    {
    RegionResult Flood(const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options, bool allowPaths)
    {
        const auto reasonAt = [&](const TileCoordsXY& tile) {
            if (options.requireEmptyTiles)
                return TileReason(view, tile, allowPaths);
            return view.isValid(tile) ? RegionReason::enclosed : RegionReason::leak;
        };
        if (auto reason = reasonAt(seed); reason != RegionReason::enclosed)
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
                if (auto reason = reasonAt(next); reason != RegionReason::enclosed)
                    return NotEnclosed(reason);
                if (options.requireEmptyTiles && region.size() >= options.maxTiles)
                    return NotEnclosed(RegionReason::tooLarge);
                region.insert(next);
                frontier.push_back(next);
            }
        }

        RegionResult result;
        result.kind = ClassifyKind(PerimeterClasses(view, region, options));
        if (allowPaths)
            result.interiorPaths = CollectInteriorPaths(view, region);
        result.enclosed = true;
        result.reason = RegionReason::enclosed;
        result.tiles.assign(region.begin(), region.end());
        result.viewEdges = CollectViewEdges(view, region);
        result.gates = CollectGates(view, result.viewEdges);
        return result;
    }
    } // namespace
} // namespace OpenRCT2::Zoo
