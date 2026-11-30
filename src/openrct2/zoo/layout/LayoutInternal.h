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
#include "../harness/TrackCursor.h"
#include "LayoutJson.h"
#include "LayoutParse.h"
#include "Footprint.h"
#include "Scatter.h"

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
    // A polygon ring ([[x, y], ...], at least 3 vertices, corners on the map); errors name `path`.
    std::optional<std::vector<TileCoordsXY>> ReadPolygon(const json_t& value, const std::string& path, const MapBounds& map, ErrorSink& errors);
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

    // M29 (D-3777): scatter, the scenery a layout strews over a region. `ParseScatter` reads one `scatter[]` entry,
    // `ParsePenScatter` the `scatter` block of a pen.
    std::optional<LayoutScatter> ParseScatter(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors);
    std::optional<LayoutScatterSpec> ParsePenScatter(const json_t& json, const std::string& path, ErrorSink& errors);

    // M31 (D-3803), LayoutPrebuiltParse.cpp: an animal entry's `state` (`ill` may not exceed the entry's `count`), and a
    // pen's `dung` (0..kMaxPenDung piles, which need an animal entry to name the species).
    constexpr int64_t kMaxPenDung = 64;
    std::optional<LayoutAnimalState> ParseAnimalState(const json_t& json, const std::string& path, uint32_t count, ErrorSink& errors);
    void CheckPenDung(const LayoutPen& pen, const std::string& path, ErrorSink& errors);

    // The items a top-level scatter plants, from the layout's own structs (never the live map): `objects` are its objects'
    // flat-only flags, in order. It keeps off paths, pens, houses, shops and water and the always-avoided tiles.
    std::vector<ScatterItem> PlanRegionScatter(
        const ParkLayout& layout, const LayoutScatter& scatter, std::span<const ScatterObjectSpec> objects);
    // The items a pen's own scatter plants on the pen's free tiles: not the pool, the water, the gate's tile or what the
    // habitat (`laidOut`) already put there.
    std::vector<ScatterItem> PlanPenScatter(
        const ParkLayout& layout, const LayoutPen& pen, const PenLayout& laidOut, std::span<const ScatterObjectSpec> objects);

    // M29 (D-3778): footprints. `ParseFootprint` reads one `footprints[]` entry; `ValidateFootprints` checks them against the
    // terrain and what else stands on the map (level, clear, owned, house doors outside, no overlap), naming
    // `$.footprints[i].rect`.
    std::optional<LayoutFootprint> ParseFootprint(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors);
    void ValidateFootprints(const ParkLayout& layout, ErrorSink& errors);
    // The plan for one footprint: a house in its rectangle is carved out. `pieces` are the shapes of its piece objects, in order.
    FootprintPlan PlanLayoutFootprint(
        const ParkLayout& layout, const LayoutFootprint& footprint, std::span<const FootprintShape> pieces);

    // The tiles a pen covers, row-major without duplicates.
    std::vector<TileCoordsXY> PenTiles(const std::vector<TileRect>& rects);

    // Where a pen's loose habitat (foliage) may not go: its pool, and any tile whose ground is not flat (small scenery
    // needs flat ground, D-3713).
    // `includeSloped` false leaves the sloped tiles out, for scenery that can stand on a slope (M29, D-3777).
    std::vector<TileCoordsXY> HabitatAvoidTiles(const ParkLayout& layout, const LayoutPen& pen, bool includeSloped = true);

    // M30 (D-3784): rides. `ParseRide` reads one `rides[]` entry.
    std::optional<LayoutRide> ParseRide(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors);
    // One piece of a layout track and where it is laid.
    struct LaidPiece
    {
        TrackElemType type{};
        TrackCursor cursor;
    };
    // The track's pieces in order, each where the last one ended; the first one's base is the track's `z`. A piece that
    // ends on a diagonal ends the list (no listed piece does).
    std::vector<LaidPiece> LayTrack(const LayoutTrack& track);
    // The checks on each ride (D-3784): every track tile on the usable map and owned; the entrance and the exit owned, off
    // the track and beside a station; nothing of the ride on a house, shop, footprint, scenery item or the park entrance.
    // Errors name `$.rides[i].track.pieces[k]`, `$.rides[i].entrance` or `$.rides[i].exit`.
    void ValidateRides(const ParkLayout& layout, ErrorSink& errors);
    // M30 (D-3787): every tile a ride of the layout stands on, its track's and its entrance's and exit's, in ride order.
    // Scatter, pen scatter and pen foliage keep off them. Empty for a layout without rides.
    std::vector<TileCoordsXY> RideTiles(const ParkLayout& layout);

    // D-3792: the path elements a starting guest may stand on, read from the built map: everything a guest can walk to
    // from the path in front of each entrance (the staff footpath graph: owned land, ramps only at their ends), leaving
    // out ramps and queue lines. Empty when no entrance has a path in front of it.
    std::vector<TileCoordsXYZ> CrowdCandidates(const ParkLayout& layout);

    // D-3793: one `marketing[]` entry, and the whole list (which also refuses a type twice). `rideCount` is the number of
    // `rides[]`, which a ride campaign indexes.
    std::optional<LayoutMarketing> ParseMarketing(const json_t& json, const std::string& path, size_t rideCount, ErrorSink& errors);
    std::vector<LayoutMarketing> ParseMarketingList(const json_t* value, const std::string& path, size_t rideCount, ErrorSink& errors);

    // M29 (D-3778): a park entrance is three tiles wide; the tile the file names and one either side of it.
    constexpr int32_t kEntranceReach = 1;
    std::vector<TileCoordsXY> EntranceTiles(const LayoutEntrance& entrance);
} // namespace OpenRCT2::Zoo::Layout::Detail
