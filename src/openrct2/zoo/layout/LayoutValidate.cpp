/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../../world/Map.h"
#include "../../world/tile_element/Slope.h"
#include "../enclosure/EnclosureDetector.h"
#include "../harness/Scenarios.h"
#include "LayoutInternal.h"
#include "Raster.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <set>

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        constexpr int32_t kLandStep = 2;
        constexpr int32_t kMinLand = 2; // kMinimumLandHeight

        int64_t Key(const TileCoordsXY& tile)
        {
            return (static_cast<int64_t>(tile.y) << 32) | static_cast<uint32_t>(tile.x);
        }

        using TileSet = std::set<int64_t>;

        TileSet ToSet(const std::vector<TileCoordsXY>& tiles)
        {
            TileSet set;
            for (const auto& tile : tiles)
                set.insert(Key(tile));
            return set;
        }

        std::string PenPath(size_t index)
        {
            return IndexPath("$.pens", index);
        }

        // ---- pens ----
        bool IsConnected(const std::vector<TileCoordsXY>& tiles)
        {
            if (tiles.empty())
                return true;
            const auto set = ToSet(tiles);
            TileSet seen{ Key(tiles.front()) };
            std::vector<TileCoordsXY> open{ tiles.front() };
            while (!open.empty())
            {
                const auto tile = open.back();
                open.pop_back();
                for (Direction edge = 0; edge < 4; edge++)
                {
                    const auto next = Across(tile, edge);
                    if (set.contains(Key(next)) && seen.insert(Key(next)).second)
                        open.push_back(next);
                }
            }
            return seen.size() == set.size();
        }

        void CheckPenShape(const LayoutPen& pen, size_t index, const std::vector<TileCoordsXY>& tiles, ErrorSink& errors)
        {
            const auto path = PenPath(index);
            const auto maxSide = static_cast<int32_t>(kMaxPenSize);
            for (size_t i = 0; i < pen.rects.size(); i++)
            {
                const auto& rect = pen.rects[i];
                const auto width = rect.x1 - rect.x0 + 1;
                const auto depth = rect.y1 - rect.y0 + 1;
                if (width > maxSide || depth > maxSide)
                    errors.add(
                        IndexPath(path + ".rects", i),
                        "the rectangle is " + std::to_string(width) + "x" + std::to_string(depth)
                            + " tiles; a pen side is at most " + std::to_string(maxSide));
            }
            if (tiles.size() > kDefaultMaxEnclosureTiles)
                errors.add(
                    path,
                    "the pen covers " + std::to_string(tiles.size()) + " tiles; a pen is at most "
                        + std::to_string(kDefaultMaxEnclosureTiles));
            if (!IsConnected(tiles))
                errors.add(path, "the pen's rectangles must form one connected area (tiles that touch along an edge)");
        }

        // Whether the two corners of a tile's edge sit at the same height. Edge e (0 = -x, 1 = +y, 2 = +x, 3 = -y) runs between
        // corners (e + 2) % 4 and (e + 3) % 4 (0 N, 1 E, 2 S, 3 W, as MapGetCornerHeight numbers them).
        bool IsEdgeFlat(const ParkLayout& layout, const TileCoordsXY& tile, Direction edge)
        {
            const auto base = layout.settledTerrain.height.at(tile);
            const auto slope = layout.settledTerrain.slopeAt(tile);
            return MapGetCornerHeight(base, slope, (edge + 2) % 4) == MapGetCornerHeight(base, slope, (edge + 3) % 4);
        }

        void CheckPenGate(const ParkLayout& layout, const LayoutPen& pen, size_t index, const TileSet& tiles, ErrorSink& errors)
        {
            if (!pen.gate.has_value())
                return;
            const auto path = PenPath(index) + ".gate";
            const auto& first = pen.rects.front();
            const auto& gate = *pen.gate;
            const bool isInFirst = gate.tile.x >= first.x0 && gate.tile.x <= first.x1 && gate.tile.y >= first.y0
                && gate.tile.y <= first.y1;
            if (!isInFirst)
                errors.add(path + ".tile", "the gate tile " + TileName(gate.tile) + " must be in the pen's first rectangle");
            if (tiles.contains(Key(Across(gate.tile, gate.edge))))
                errors.add(path + ".edge", "the gate's edge is not on the pen's boundary (the tile across it is inside the pen)");
            // The engine has no sloped door frames (D-3714), so a gate stands on a flat edge; the fence beside it may slope.
            else if (isInFirst && !IsEdgeFlat(layout, gate.tile, gate.edge))
                errors.add(
                    path,
                    "the gate's edge on tile " + TileName(gate.tile) + " slopes; a gate needs a flat edge (move it along the fence or level the ground)");
        }

        void CheckPenPool(const LayoutPen& pen, size_t index, const TileSet& tiles, const ParkLayout& layout, ErrorSink& errors)
        {
            if (!pen.pool.has_value())
                return;
            const auto path = PenPath(index) + ".pool";
            const auto& pool = *pen.pool;
            for (size_t i = 0; i < pool.rects.size(); i++)
            {
                const auto& rect = pool.rects[i];
                const auto rectPath = IndexPath(path + ".rects", i);
                bool isReported = false;
                for (int32_t y = rect.y0; y <= rect.y1 && !isReported; y++)
                {
                    for (int32_t x = rect.x0; x <= rect.x1 && !isReported; x++)
                    {
                        const TileCoordsXY tile{ x, y };
                        const bool isInterior = tiles.contains(Key(tile)) && tiles.contains(Key(Across(tile, 0)))
                            && tiles.contains(Key(Across(tile, 1))) && tiles.contains(Key(Across(tile, 2)))
                            && tiles.contains(Key(Across(tile, 3)));
                        if (!isInterior)
                        {
                            errors.add(
                                rectPath,
                                "tile " + TileName(tile) + " is on the pen's rim or outside it; flooding strips fences, so a pool keeps one tile in from the edge");
                            isReported = true;
                            continue;
                        }
                        const int32_t floor = layout.settledTerrain.height.at(tile) - pool.depth * kLandStep;
                        if (floor < kMinLand)
                        {
                            errors.add(path + ".depth", "a pool " + std::to_string(pool.depth) + " steps deep at tile " + TileName(tile) + " would go below the lowest land height");
                            isReported = true;
                        }
                    }
                }
            }
            if (pool.glass.has_value() && pen.rects.size() != 1)
                errors.add(path + ".glass", "a viewing pane needs a single-rect pen (this pen has several rectangles)");
        }

        std::vector<TileCoordsXY> PoolTiles(const LayoutPen& pen)
        {
            return pen.pool.has_value() ? PenTiles(pen.pool->rects) : std::vector<TileCoordsXY>{};
        }

        void CheckPenHabitat(const ParkLayout& parkLayout, const LayoutPen& pen, size_t index, const TileSet& penTiles, ErrorSink& errors)
        {
            const auto path = PenPath(index) + ".habitat";
            const auto& habitat = pen.habitat;
            const auto& first = pen.rects.front();
            const auto firstWidth = static_cast<uint32_t>(first.x1 - first.x0 + 1);
            bool isWithinLimits = true;
            const auto limit = [&](const char* key, uint32_t value, uint32_t max) {
                if (value > max)
                {
                    errors.add(path + "." + key, std::to_string(value) + " is over this pen's limit of " + std::to_string(max));
                    isWithinLimits = false;
                }
            };
            limit("troughs", habitat.troughs, kMaxPenItems);
            limit("enrichment", habitat.enrichment, kMaxPenItems);
            limit("ponds", habitat.ponds, firstWidth > 2 ? firstWidth - 2 : 0);
            if (!isWithinLimits)
                return;

            std::vector<PenRect> rects;
            for (const auto& rect : pen.rects)
                rects.push_back({ { rect.x0, rect.y0 }, { rect.x1, rect.y1 } });
            const PenSpec spec{ {}, 0, habitat.troughs, habitat.enrichment, habitat.foliage, habitat.ponds, {} };
            const auto poolTiles = PoolTiles(pen);
            const auto layout = LayOutShapedPen(
                rects, spec, pen.gate.has_value() ? std::optional(pen.gate->tile) : std::nullopt,
                HabitatAvoidTiles(parkLayout, pen));
            if (layout.foliage.size() < habitat.foliage)
                errors.add(
                    path + ".foliage",
                    std::to_string(habitat.foliage) + " foliage items do not fit; the pen has room for "
                        + std::to_string(layout.foliage.size()));
            // LayOutPen puts troughs and enrichment at fixed offsets from the first rect's east edge and ponds on its second
            // row from the south, with no width check, so a narrow first rect pushes them out past the fence.
            const std::array<std::pair<const char*, const std::vector<TileCoordsXY>*>, 3> placed{ {
                { "troughs", &layout.troughs }, { "enrichment", &layout.enrichment }, { "ponds", &layout.ponds } } };
            bool isOutside = false;
            for (const auto& [key, items] : placed)
            {
                const auto it = std::find_if(items->begin(), items->end(), [&penTiles](const TileCoordsXY& t) { return !penTiles.contains(Key(t)); });
                if (it != items->end())
                {
                    errors.add(path + "." + key, "would land at tile " + TileName(*it) + ", outside the pen (the first rectangle is too narrow for " + std::to_string(items->size()) + " of them)");
                    isOutside = true;
                }
            }
            if (isOutside)
                return;
            const auto pool = ToSet(poolTiles);
            for (const auto* items : { &layout.troughs, &layout.enrichment, &layout.ponds })
            {
                const auto it = std::find_if(items->begin(), items->end(), [&pool](const TileCoordsXY& t) { return pool.contains(Key(t)); });
                if (it != items->end())
                {
                    errors.add(path, "a trough, enrichment item or pond would land on pool tile " + TileName(*it));
                    return;
                }
            }
            // Troughs, enrichment and ponds stand on fixed tiles, so they need flat ground there (D-3713).
            for (const auto* items : { &layout.troughs, &layout.enrichment, &layout.ponds })
            {
                const auto it = std::find_if(items->begin(), items->end(), [&parkLayout](const TileCoordsXY& t) {
                    return parkLayout.settledTerrain.slopeAt(t) != kTileSlopeFlat;
                });
                if (it != items->end())
                {
                    errors.add(path, "a trough, enrichment item or pond would land on uneven ground at tile " + TileName(*it));
                    return;
                }
            }
        }

        // Pens in file order; returns each tile's first owner.
        std::map<int64_t, size_t> CheckPens(const ParkLayout& layout, ErrorSink& errors)
        {
            std::map<int64_t, size_t> owner;
            for (size_t index = 0; index < layout.pens.size(); index++)
            {
                const auto& pen = layout.pens[index];
                const auto tiles = PenTiles(pen.rects);
                const auto tileSet = ToSet(tiles);
                CheckPenShape(pen, index, tiles, errors);

                for (size_t i = 0; i < pen.rects.size(); i++)
                {
                    const auto& rect = pen.rects[i];
                    bool isReported = false;
                    for (int32_t y = rect.y0; y <= rect.y1 && !isReported; y++)
                    {
                        for (int32_t x = rect.x0; x <= rect.x1 && !isReported; x++)
                        {
                            const auto it = owner.find(Key({ x, y }));
                            if (it == owner.end() || it->second == index)
                                continue;
                            errors.add(
                                IndexPath(PenPath(index) + ".rects", i),
                                "overlaps " + PenPath(it->second) + " at tile " + TileName({ x, y }));
                            isReported = true;
                        }
                    }
                }
                for (const auto& tile : tiles)
                    owner.emplace(Key(tile), index);

                CheckPenGate(layout, pen, index, tileSet, errors);
                CheckPenPool(pen, index, tileSet, layout, errors);
                CheckPenHabitat(layout, pen, index, tileSet, errors);
            }
            return owner;
        }

        // ---- ground under paths, the entrance and shops ----
        // How a tile's slope suits a path.
        enum class PathGround : uint8_t
        {
            flat,
            rampAlongX,
            rampAlongY,
            raisedCorner, // the engine lays a flat path one step up
            uneven,
            steep,
        };

        PathGround ClassifyForPath(uint8_t slope)
        {
            if ((slope & kTileSlopeDiagonalFlag) != 0)
                return PathGround::steep;
            switch (slope & kTileSlopeRaisedCornersMask)
            {
                case kTileSlopeFlat:
                    return PathGround::flat;
                case kTileSlopeNESideUp:
                case kTileSlopeSWSideUp:
                    return PathGround::rampAlongX;
                case kTileSlopeSESideUp:
                case kTileSlopeNWSideUp:
                    return PathGround::rampAlongY;
                case kTileSlopeNCornerDown:
                case kTileSlopeECornerDown:
                case kTileSlopeSCornerDown:
                case kTileSlopeWCornerDown:
                    return PathGround::raisedCorner;
                default:
                    return PathGround::uneven;
            }
        }

        std::string GroundProblem(PathGround ground, const TileCoordsXY& tile, bool isRunAlongX, bool isSingleTile)
        {
            const auto where = " at tile " + TileName(tile);
            switch (ground)
            {
                case PathGround::steep:
                    return "a path cannot cross a steep (diagonal) slope" + where;
                case PathGround::uneven:
                    return "a path cannot cross uneven ground (a corner or valley slope)" + where;
                case PathGround::rampAlongX:
                case PathGround::rampAlongY:
                    if (!isSingleTile && isRunAlongX != (ground == PathGround::rampAlongX))
                        return "the path runs across a slope, not along it" + where;
                    return {};
                default:
                    return {};
            }
        }

        void CheckPathGround(const LayoutPath& path, size_t index, const ParkLayout& layout, ErrorSink& errors)
        {
            const auto tiles = RunTiles(path);
            const bool isRunAlongX = path.from.y == path.to.y;
            for (const auto& tile : tiles)
            {
                const auto ground = ClassifyForPath(layout.settledTerrain.slopeAt(tile));
                if (const auto problem = GroundProblem(ground, tile, isRunAlongX, tiles.size() == 1); !problem.empty())
                {
                    errors.add(IndexPath("$.paths", index), problem);
                    return;
                }
            }
        }

        // An entrance or a shop stands on flat ground.
        void CheckFlat(const std::string& path, const TileCoordsXY& tile, const ParkLayout& layout, ErrorSink& errors)
        {
            const auto slope = layout.settledTerrain.slopeAt(tile);
            if (slope == kTileSlopeFlat)
                return;
            errors.add(
                path,
                std::string("needs flat ground, but tile ") + TileName(tile)
                    + ((slope & kTileSlopeDiagonalFlag) != 0 ? " is on a steep (diagonal) slope" : " slopes"));
        }

        void CheckInsidePen(
            const std::string& path, const TileCoordsXY& tile, const std::map<int64_t, size_t>& owner, ErrorSink& errors)
        {
            const auto it = owner.find(Key(tile));
            if (it != owner.end())
                errors.add(path, "tile " + TileName(tile) + " is inside " + PenPath(it->second));
        }

        // A path may run through a pen only when the pen is a net pen with a door (D-3744); every other pen refuses it.
        // Returns whether the path was refused for being inside a pen.
        bool CheckPathInPens(
            const std::vector<TileCoordsXY>& tiles, size_t pathIndex, const ParkLayout& layout,
            const std::map<int64_t, size_t>& owner, std::set<size_t>& doorless, ErrorSink& errors)
        {
            for (const auto& tile : tiles)
            {
                const auto it = owner.find(Key(tile));
                if (it == owner.end())
                    continue;
                const auto& pen = layout.pens[it->second];
                if (!IsNetPen(pen))
                {
                    CheckInsidePen(IndexPath("$.paths", pathIndex), tile, owner, errors);
                    return true;
                }
                if (!pen.door.has_value() && doorless.insert(it->second).second)
                    errors.add(
                        PenPath(it->second),
                        "path " + std::to_string(pathIndex) + " runs through this net pen, which needs a \"door\" for the crossing "
                        "(the net door goes where the path meets the net)");
            }
            return false;
        }

        void CheckGround(const ParkLayout& layout, const std::map<int64_t, size_t>& owner, ErrorSink& errors)
        {
            std::set<size_t> doorless;
            for (size_t i = 0; i < layout.paths.size(); i++)
            {
                const auto& path = layout.paths[i];
                if (path.bridge.has_value())
                    continue; // a deck is not on the ground; CheckBridges looks at it (D-3776)
                const auto tiles = RunTiles(path);
                if (CheckPathInPens(tiles, i, layout, owner, doorless, errors))
                    continue;
                CheckPathGround(path, i, layout, errors);
            }
            for (const auto& entrance : layout.entrances)
            {
                CheckInsidePen(entrance.path + ".tile", entrance.tile, owner, errors);
                CheckFlat(entrance.path + ".tile", entrance.tile, layout, errors);
            }
            for (size_t i = 0; i < layout.shops.size(); i++)
            {
                const auto path = IndexPath("$.shops", i) + ".tile";
                CheckInsidePen(path, layout.shops[i].tile, owner, errors);
                CheckFlat(path, layout.shops[i].tile, layout, errors);
            }
        }

        // ---- water ----
        // M29 (D-3774, D-3775): the checks for the syntax that came with polygons and shore. A rect-only body keeps the
        // old rule, where a tile the ground already stands at or above the level is silently left dry.
        // Land beside a body must not be lower than the water: ShoreRings only brings land down, so a bank under the level
        // would have the water standing above it.
        void CheckBank(
            const LayoutWater& body, const std::string& path, const std::vector<TileCoordsXY>& tiles, const ParkLayout& layout,
            ErrorSink& errors)
        {
            std::set<int64_t> wet;
            for (const auto& other : layout.water)
                for (const auto& tile : WaterTiles(other, layout.width, layout.height))
                    wet.insert(Key(tile));
            for (const auto& moat : layout.moats)
                if (moat.kind == MoatKind::water)
                    for (const auto& tile : PenTiles(moat.rects))
                        wet.insert(Key(tile));
            for (const auto& tile : tiles)
            {
                for (int32_t dy = -1; dy <= 1; dy++)
                {
                    for (int32_t dx = -1; dx <= 1; dx++)
                    {
                        const TileCoordsXY bank{ tile.x + dx, tile.y + dy };
                        const bool isInterior = bank.x >= 1 && bank.y >= 1 && bank.x <= layout.width - 2 && bank.y <= layout.height - 2;
                        if (!isInterior || wet.contains(Key(bank)) || layout.settledTerrain.height.at(bank) >= body.level)
                            continue;
                        errors.add(
                            path,
                            "the land at tile " + TileName(bank) + " beside the water is at height "
                                + std::to_string(layout.settledTerrain.height.at(bank)) + ", below the water level "
                                + std::to_string(body.level) + ", so the water would stand above it; raise the bank to the level");
                        return;
                    }
                }
            }
        }

        void CheckWaterShape(const LayoutWater& body, const std::string& path, const std::vector<TileCoordsXY>& tiles, const ParkLayout& layout, ErrorSink& errors)
        {
            for (size_t j = 0; j < body.polygons.size(); j++)
            {
                if (PolygonTiles(body.polygons[j], layout.width, layout.height).empty())
                    errors.add(IndexPath(path + ".polygons", j), "the polygon covers no tile centre on the usable map");
            }
            if (body.polygons.empty() && !body.shore)
                return;
            const auto isDry = [&](const TileCoordsXY& tile) { return layout.settledTerrain.height.at(tile) >= body.level; };
            const auto dry = std::find_if(tiles.begin(), tiles.end(), isDry);
            if (dry != tiles.end())
                errors.add(
                    path,
                    "tile " + TileName(*dry) + " of the water body stands at height " + std::to_string(layout.settledTerrain.height.at(*dry))
                        + ", not below the water level " + std::to_string(body.level) + " (" + std::to_string(std::count_if(tiles.begin(), tiles.end(), isDry))
                        + " tiles would stay dry)");
            CheckBank(body, path, tiles, layout, errors);
        }

        void CheckWater(const ParkLayout& layout, const std::map<int64_t, size_t>& owner, ErrorSink& errors)
        {
            // What stands on each tile that water would damage, by tile.
            std::map<int64_t, std::string> occupant;
            for (size_t i = 0; i < layout.paths.size(); i++)
                if (!layout.paths[i].bridge.has_value()) // a deck stands over the water it crosses
                    for (const auto& tile : RunTiles(layout.paths[i]))
                        occupant.emplace(Key(tile), IndexPath("$.paths", i));
            for (const auto& entrance : layout.entrances)
                occupant.emplace(Key(entrance.tile), entrance.path);
            for (size_t i = 0; i < layout.shops.size(); i++)
                occupant.emplace(Key(layout.shops[i].tile), IndexPath("$.shops", i));
            for (const auto& [key, penIndex] : owner)
                occupant[key] = PenPath(penIndex);

            for (size_t w = 0; w < layout.water.size(); w++)
            {
                const auto& body = layout.water[w];
                const auto tiles = WaterTiles(body, layout.width, layout.height);
                std::set<std::string> reported;
                for (const auto& tile : tiles)
                {
                    if (layout.settledTerrain.height.at(tile) >= body.level)
                        continue;
                    const auto it = occupant.find(Key(tile));
                    if (it == occupant.end() || !reported.insert(it->second).second)
                        continue;
                    errors.add(IndexPath("$.water", w), "water at level " + std::to_string(body.level) + " floods tile " + TileName(tile) + " of " + it->second);
                }
                CheckWaterShape(body, IndexPath("$.water", w), tiles, layout, errors);
            }
        }
    } // namespace

    void ValidateLayoutGeometry(const ParkLayout& layout, ErrorSink& errors)
    {
        const auto owner = CheckPens(layout, errors);
        CheckGround(layout, owner, errors);
        CheckWater(layout, owner, errors);
        CheckBridges(layout, owner, errors);
        ValidateExhibits(layout, owner, errors);
        ValidateFootprints(layout, errors);
        ValidateRides(layout, errors);
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
