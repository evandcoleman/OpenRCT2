/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../harness/Scenarios.h"
#include "LayoutJson.h"
#include "LayoutParse.h"

#include <map>
#include <span>
#include <string>
#include <vector>

namespace OpenRCT2::Zoo::Layout::Detail
{
    // The parts of ParseLayout that live in their own files. Both run on a layout every field of which read cleanly.

    // Folds the base height, the heightmap and the regions into one grid (D-3701), matches each border cell to its
    // interior neighbour so no ring of slopes forms at the map edge, and settles the slopes into
    // `layout.settledTerrain`. Reports a heightmap that cannot be read or does not fit.
    void ResolveLayoutTerrain(ParkLayout& layout, const HeightmapReader& readHeightmap, const std::string& layoutDir, ErrorSink& errors);

    // M29 (D-3774): one `water[]` entry: its level, rects, polygons and shore flag.
    std::optional<LayoutWater> ParseWater(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors);
    // The tiles a water body covers: its rects together with its polygons' rasterised tiles, on the usable part of the map,
    // row-major without duplicates.
    std::vector<TileCoordsXY> WaterTiles(const LayoutWater& body, int32_t width, int32_t height);
    // The usable tiles one polygon covers (the map border is left out), row-major.
    std::vector<TileCoordsXY> PolygonTiles(std::span<const TileCoordsXY> ring, int32_t width, int32_t height);

    // M29 (D-3776): the checks for bridge decks (blockers, clearance, water, landings). `owner` is each pen tile's first pen.
    void CheckBridges(const ParkLayout& layout, const std::map<int64_t, size_t>& owner, ErrorSink& errors);

    // The checks that need the whole layout and its terrain (D-3706, D-3707): pens (overlap, limits, shape, gate, pool,
    // habitat), paths, the entrance and shops on usable ground, water that would flood something, money.
    void ValidateLayoutGeometry(const ParkLayout& layout, ErrorSink& errors);

    // M26 (D-3742..D-3744): houses, moats and walk-through net pens. The pure geometry the validator, the object check and the
    // builder share.
    // The tile across `edge` of `tile` (0 = -x, 1 = +y, 2 = +x, 3 = -y, the builder's edges).
    TileCoordsXY Across(const TileCoordsXY& tile, Direction edge);
    // Every tile of a path run, end to end.
    std::vector<TileCoordsXY> RunTiles(const LayoutPath& path);
    // Whether the pen's barrier is the net wall, which lets paths through (D-3744).
    bool IsNetPen(const LayoutPen& pen);
    // The nine tiles under a house, row-major.
    std::vector<TileCoordsXY> HouseFootprint(const LayoutHouse& house);
    // The tiles just outside the footprint, on the side the house faces, where the entrance and the exit stand.
    struct HouseDoors
    {
        TileCoordsXY entrance;
        TileCoordsXY exit;
    };
    HouseDoors DoorsOf(const LayoutHouse& house);
    // The pen's boundary edges that face a moat tile: the edges that get no fence (D-3743).
    std::vector<PenEdge> MoatEdges(const ParkLayout& layout, const LayoutPen& pen);
    // The pen's boundary edges where a path inside meets a path outside: where a net pen needs its door (D-3744). Empty
    // for a pen that is not a net pen.
    std::vector<PenEdge> NetCrossings(const ParkLayout& layout, const LayoutPen& pen);
    // The checks for houses, moats and net pens; `owner` is each pen tile's first pen.
    void ValidateExhibits(const ParkLayout& layout, const std::map<int64_t, size_t>& owner, ErrorSink& errors);

    // The tiles a pen covers, row-major without duplicates.
    std::vector<TileCoordsXY> PenTiles(const std::vector<TileRect>& rects);

    // Where a pen's loose habitat (foliage) may not go: its pool, and any tile whose ground is not flat (small scenery
    // needs flat ground, D-3713).
    std::vector<TileCoordsXY> HabitatAvoidTiles(const ParkLayout& layout, const LayoutPen& pen);
} // namespace OpenRCT2::Zoo::Layout::Detail
