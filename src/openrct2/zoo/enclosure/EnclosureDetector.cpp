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
#include "../welfare/Habitat.h"
#include "MoatEdge.h"

#include <algorithm>
#include <array>
#include <deque>
#include <optional>
#include <set>
#include <tuple>
#include <vector>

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

        // The moat on the edge holds under `mode` (D-3737, D-3738).
        bool MoatBlocks(const IEnclosureMapView& view, const TileCoordsXY& from, Direction direction, MoatMode mode)
        {
            if (mode == MoatMode::off)
                return false;
            const auto moat = MoatOnEdge(view, from, direction);
            return moat.has_value() && (mode == MoatMode::blockAll || *moat == MoatKind::dry);
        }

        // The mode a flood runs its moat pass under: a keeper's ring (no empty tiles needed) is bounded by walls alone.
        MoatMode MoatModeOf(const DetectorOptions& options)
        {
            return options.requireEmptyTiles ? options.moats : MoatMode::off;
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
            const IEnclosureMapView& view, const std::set<TileCoordsXY, TileOrder>& region, const DetectorOptions& options,
            MoatMode moats)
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
                    // A perimeter edge with no wall is held by a moat (D-3741).
                    perimeter.push_back(classes.empty() && MoatBlocks(view, tile, d, moats) ? BarrierClass::moat : EdgeClass(classes));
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

        // Whether `tile` is more of the moat that `kind` names, beside a pen edge whose lower corner stands at `penLowZ`.
        bool IsMoatTile(const IEnclosureMapView& view, const TileCoordsXY& tile, MoatKind kind, int32_t penLowZ)
        {
            const auto depth = view.contents(tile).waterDepth;
            if (kind == MoatKind::water)
                return depth >= kDeepWaterDepthZ;
            return depth < kDeepWaterDepthZ && view.surfaceZ(tile) + kMoatMinDropZ <= penLowZ;
        }

        // D-3740: past a moat edge, a footpath at most kMoatViewReach moat tiles beyond the pen views across it. Only the
        // edges that moats alone hold (no wall) count; the pen side of the view is not a wall, so it is never a gate.
        std::vector<ViewEdge> CollectMoatViewEdges(
            const IEnclosureMapView& view, const std::set<TileCoordsXY, TileOrder>& region, const DetectorOptions& options)
        {
            const auto mode = MoatModeOf(options);
            std::vector<ViewEdge> edges;
            for (const auto& tile : region)
            {
                for (Direction d = 0; d < kNumOrthogonalDirections; d++)
                {
                    if (region.contains(Neighbour(tile, d)) || !MoatBlocks(view, tile, d, mode)
                        || IsEdgeBlocked(view, tile, d, options.animalClearance, options.minBarrierStrength))
                        continue;
                    const auto kind = *MoatOnEdge(view, tile, d);
                    const auto penLowZ = view.edgeLowZ(tile, d);
                    auto at = Neighbour(tile, d);
                    for (int32_t moatTiles = 1; moatTiles <= kMoatViewReach + 1 && view.isValid(at); moatTiles++, at = Neighbour(at, d))
                    {
                        if (const auto pathZ = view.contents(at).lowestPathZ; pathZ.has_value())
                        {
                            // A path on the first tile is beside the pen already (CollectViewEdges).
                            if (moatTiles > 1)
                                edges.push_back({ TileCoordsXYZ{ at, *pathZ / kCoordsZStep }, DirectionReverse(d) });
                            break;
                        }
                        if (moatTiles > kMoatViewReach || !IsMoatTile(view, at, kind, penLowZ))
                            break;
                    }
                }
            }
            std::sort(edges.begin(), edges.end(), ViewEdgeLess);
            edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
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
        // A line the moat pass cannot cross proves nothing about it, so lines stop at the edges either pass holds.
        const auto moats = MoatModeOf(options);
        for (Direction d = 0; d < kNumOrthogonalDirections; d++)
        {
            for (auto tile = seed; !IsEdgeBlocked(view, tile, d, options.animalClearance, options.minBarrierStrength)
                 && !MoatBlocks(view, tile, d, moats);)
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
        RegionResult Flood(
            const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options, bool allowPaths,
            MoatMode moats);
    }

    RegionResult DetectRegion(const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options)
    {
        auto result = Flood(view, seed, options, false, MoatMode::off);
        // A path inside is fine in one case only (D-3108): the region turns out to be an aviary. Every other outcome is
        // the answer the pen detector always gave, byte for byte.
        if (result.reason == RegionReason::pathInside && options.allowGuestPaths && options.requireEmptyTiles)
        {
            auto withPaths = Flood(view, seed, options, true, MoatMode::off);
            if (withPaths.enclosed && withPaths.kind == ExhibitKind::aviary)
                return withPaths;
        }
        // M26 (D-3737): only a region the walls do not close gets the moat pass, so every wall-closed region is unchanged.
        const auto moats = MoatModeOf(options);
        if (result.enclosed || moats == MoatMode::off)
            return result;
        auto moated = Flood(view, seed, options, false, moats);
        return moated.enclosed ? moated : result;
    }

    namespace
    {
    // A deep pool inside the pen is not a moat (D-3736 review fix). The moat pass blocks every step from shallow onto deep
    // water, so a flood from land cuts such a pool out while a flood from the pool takes the land too. Whether a deep tile
    // is moat depends on what lies outside, not on the step: a body of deep water whose every dry neighbour is already in
    // the region is inside it, and joins it. A body that reaches the map edge, a tile outside the region or `maxTiles`
    // is moat. The result is the same whichever tile the flood started from.
    template<typename TReasonAt>
    std::optional<RegionReason> AbsorbEnclosedPools(
        const IEnclosureMapView& view, const DetectorOptions& options, const TReasonAt& reasonAt,
        std::set<TileCoordsXY, TileOrder>& region)
    {
        const auto isDeep = [&](const TileCoordsXY& tile) { return view.contents(tile).waterDepth >= kDeepWaterDepthZ; };
        std::set<TileCoordsXY, TileOrder> seen;
        std::vector<std::set<TileCoordsXY, TileOrder>> pools;
        for (const auto& tile : region)
        {
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            {
                const auto start = Neighbour(tile, d);
                if (region.contains(start) || seen.contains(start)
                    || MoatOnEdge(view, tile, d) != std::optional{ MoatKind::water }
                    || IsEdgeBlocked(view, tile, d, options.animalClearance, options.minBarrierStrength))
                    continue;
                std::set<TileCoordsXY, TileOrder> body{ start };
                std::deque<TileCoordsXY> frontier{ start };
                bool reachesOutside = false;
                while (!frontier.empty())
                {
                    const auto at = frontier.front();
                    frontier.pop_front();
                    for (Direction e = 0; e < kNumOrthogonalDirections; e++)
                    {
                        const auto next = Neighbour(at, e);
                        if (IsEdgeBlocked(view, at, e, options.animalClearance, options.minBarrierStrength)
                            || body.contains(next))
                            continue;
                        if (!view.isValid(next) || (!isDeep(next) && !region.contains(next)))
                            reachesOutside = true;
                        else if (isDeep(next) && !region.contains(next))
                        {
                            reachesOutside = reachesOutside || body.size() >= options.maxTiles;
                            body.insert(next);
                            frontier.push_back(next);
                        }
                    }
                }
                seen.insert(body.begin(), body.end());
                if (!reachesOutside)
                    pools.push_back(std::move(body));
            }
        }
        for (const auto& pool : pools)
        {
            for (const auto& tile : pool)
            {
                if (auto reason = reasonAt(tile); reason != RegionReason::enclosed)
                    return reason;
                if (region.size() >= options.maxTiles)
                    return RegionReason::tooLarge;
                region.insert(tile);
            }
        }
        return std::nullopt;
    }

    RegionResult Flood(
        const IEnclosureMapView& view, const TileCoordsXY& seed, const DetectorOptions& options, bool allowPaths, MoatMode moats)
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
                if (IsEdgeBlocked(view, tile, d, options.animalClearance, options.minBarrierStrength)
                    || MoatBlocks(view, tile, d, moats))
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

        if (moats == MoatMode::blockAll)
        {
            if (const auto reason = AbsorbEnclosedPools(view, options, reasonAt, region); reason.has_value())
                return NotEnclosed(*reason);
        }

        RegionResult result;
        result.kind = ClassifyKind(PerimeterClasses(view, region, options, moats));
        if (allowPaths)
            result.interiorPaths = CollectInteriorPaths(view, region);
        result.enclosed = true;
        result.reason = RegionReason::enclosed;
        result.tiles.assign(region.begin(), region.end());
        result.viewEdges = CollectViewEdges(view, region);
        result.gates = CollectGates(view, result.viewEdges);
        if (moats != MoatMode::off)
        {
            auto views = CollectMoatViewEdges(view, region, options);
            result.viewEdges.insert(result.viewEdges.end(), views.begin(), views.end());
            std::sort(result.viewEdges.begin(), result.viewEdges.end(), ViewEdgeLess);
        }
        return result;
    }
    } // namespace
} // namespace OpenRCT2::Zoo
