/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../../world/tile_element/Slope.h"
#include "LayoutInternal.h"

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        using Tiles = std::vector<TileCoordsXY>;

        void Append(Tiles& into, const Tiles& more)
        {
            into.insert(into.end(), more.begin(), more.end());
        }

        // What stands on the map, by kind, straight from the layout (not the live map).
        struct Obstacles
        {
            Tiles paths;
            Tiles pens;
            Tiles houses;
            Tiles footprints;
            Tiles shops;
            Tiles water;
            Tiles rides; // M30 (D-3787)
        };

        Obstacles ObstaclesOf(const ParkLayout& layout)
        {
            Obstacles found;
            for (const auto& path : layout.paths)
                Append(found.paths, RunTiles(path));
            for (const auto& pen : layout.pens)
                Append(found.pens, PenTiles(pen.rects));
            for (const auto& moat : layout.moats)
                Append(found.pens, PenTiles(moat.rects));
            for (const auto& house : layout.houses)
            {
                Append(found.houses, HouseFootprint(house));
                const auto doors = DoorsOf(house);
                found.houses.push_back(doors.entrance);
                found.houses.push_back(doors.exit);
            }
            for (const auto& footprint : layout.footprints)
                Append(found.footprints, PenTiles({ footprint.rect }));
            for (const auto& shop : layout.shops)
                found.shops.push_back(shop.tile);
            for (const auto& body : layout.water)
                Append(found.water, WaterTiles(body, layout.width, layout.height));
            found.rides = RideTiles(layout);
            return found;
        }

        // Tiles nothing may be planted on, whatever the avoid flags say.
        Tiles AlwaysBlocked(const ParkLayout& layout, const Obstacles& obstacles)
        {
            Tiles blocked;
            for (const auto* tiles : { &obstacles.paths, &obstacles.pens, &obstacles.houses, &obstacles.footprints, &obstacles.shops, &obstacles.water, &obstacles.rides })
                Append(blocked, *tiles);
            for (const auto& item : layout.scenery)
                blocked.push_back(item.tile);
            for (const auto& spawn : layout.peepSpawns)
                blocked.push_back(spawn.tile);
            for (const auto& entrance : layout.entrances)
                Append(blocked, EntranceTiles(entrance));
            for (const auto& rect : layout.unown)
                Append(blocked, PenTiles({ rect }));
            return blocked;
        }

        // The tiles that keep `margin` clear round them: the kinds the avoid flags name.
        Tiles MarginTiles(const Obstacles& obstacles, const LayoutScatterAvoid& avoid)
        {
            Tiles tiles;
            const std::pair<bool, const Tiles*> kinds[]{ { avoid.paths, &obstacles.paths }, { avoid.pens, &obstacles.pens },
                                                         { avoid.houses, &obstacles.houses }, { avoid.footprints, &obstacles.footprints },
                                                         { avoid.shops, &obstacles.shops },
                                                         { avoid.water, &obstacles.water } };
            for (const auto& [isAvoided, found] : kinds)
                if (isAvoided)
                    Append(tiles, *found);
            return tiles;
        }

        std::function<bool(const TileCoordsXY&)> FlatGround(const ParkLayout& layout)
        {
            return [&layout](const TileCoordsXY& tile) { return layout.settledTerrain.slopeAt(tile) == kTileSlopeFlat; };
        }
    } // namespace

    std::vector<ScatterItem> PlanRegionScatter(
        const ParkLayout& layout, const LayoutScatter& scatter, std::span<const ScatterObjectSpec> objects)
    {
        // With no land owned nothing can be built; the builder refuses every placement there.
        if (!layout.ownAll)
            return {};
        const auto obstacles = ObstaclesOf(layout);
        const auto tiles = scatter.polygon.has_value() ? PolygonTiles(*scatter.polygon, layout.width, layout.height)
                                                       : PenTiles(scatter.rects);
        const auto blocked = AlwaysBlocked(layout, obstacles);
        const auto avoid = MarginTiles(obstacles, scatter.avoid);
        return PlanScatter(
            { tiles, objects, scatter.spec.density, scatter.spec.seed, blocked, avoid, scatter.avoid.margin, FlatGround(layout) });
    }

    std::vector<ScatterItem> PlanPenScatter(
        const ParkLayout& layout, const LayoutPen& pen, const PenLayout& laidOut, std::span<const ScatterObjectSpec> objects)
    {
        if (!pen.scatter.has_value() || !layout.ownAll)
            return {};
        // What the habitat keeps clear (the pool and a walk-through pen's path, D-3744, but not the slopes: scatter objects
        // stand on them), what it already put in the pen, the water, the gate's tile and explicit scenery stay clear.
        auto blocked = HabitatAvoidTiles(layout, pen, false);
        for (const auto* items : { &laidOut.troughs, &laidOut.enrichment, &laidOut.ponds, &laidOut.foliage })
            Append(blocked, *items);
        if (pen.gate.has_value())
            blocked.push_back(pen.gate->tile);
        for (const auto& item : layout.scenery)
            blocked.push_back(item.tile);
        Append(blocked, ObstaclesOf(layout).water);
        const auto tiles = PenTiles(pen.rects);
        return PlanScatter({ tiles, objects, pen.scatter->density, pen.scatter->seed, blocked, {}, 0, FlatGround(layout) });
    }
} // namespace OpenRCT2::Zoo::Layout::Detail

namespace OpenRCT2::Zoo::Layout::Detail
{
    std::vector<TileCoordsXY> EntranceTiles(const LayoutEntrance& entrance)
    {
        std::vector<TileCoordsXY> tiles;
        for (int32_t dy = -kEntranceReach; dy <= kEntranceReach; dy++)
            for (int32_t dx = -kEntranceReach; dx <= kEntranceReach; dx++)
                tiles.emplace_back(entrance.tile.x + dx, entrance.tile.y + dy);
        return tiles;
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
