/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M26 (D-3742..D-3744): what a layout's houses, moats and walk-through net pens need of the ground and of each other.

#include "../../world/Map.h"
#include "../../world/tile_element/Slope.h"
#include "../harness/Scenarios.h"
#include "LayoutInternal.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <set>
#include <string>

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        // Direction: 0 = -x, 1 = +y, 2 = +x, 3 = -y (the builder's edges).
        constexpr std::array<TileCoordsXY, 4> kStep{ TileCoordsXY{ -1, 0 }, TileCoordsXY{ 0, 1 }, TileCoordsXY{ 1, 0 },
                                                     TileCoordsXY{ 0, -1 } };
        constexpr int32_t kHouseSide = 3;
        // Two land steps, in land-height units (kMoatMinDropZ).
        constexpr int32_t kMoatMinDropUnits = 4;
        static_assert(kMoatMinDropUnits * kCoordsZStep == kMoatMinDropZ);
        constexpr int32_t kLandStep = 2;
        constexpr int32_t kMaxMoatRun = 64; // a straight run of moat tiles the view walk gives up on

        using TileSet = std::set<int64_t>;

        int64_t Key(const TileCoordsXY& tile)
        {
            return (static_cast<int64_t>(tile.y) << 32) | static_cast<uint32_t>(tile.x);
        }

        std::string HousePath(size_t index)
        {
            return IndexPath("$.houses", index);
        }

        std::string MoatPath(size_t index)
        {
            return IndexPath("$.moats", index);
        }

        std::string PenPath(size_t index)
        {
            return IndexPath("$.pens", index);
        }

        // Land height of the lower or higher of the two corners of `tile`'s `edge`.
        int32_t EdgeCorner(const TerrainGrid& terrain, const TileCoordsXY& tile, Direction edge, bool isHigher)
        {
            const auto base = terrain.height.at(tile);
            const auto slope = terrain.slopeAt(tile);
            const auto first = MapGetCornerHeight(base, slope, (edge + 2) % 4);
            const auto second = MapGetCornerHeight(base, slope, (edge + 3) % 4);
            return isHigher ? std::max(first, second) : std::min(first, second);
        }

        // ---- who stands where ----
        // The tiles a layout already uses, by tile, with the JSON path of the user.
        using Occupants = std::map<int64_t, std::string>;

        Occupants PathOccupants(const ParkLayout& layout)
        {
            Occupants occupant;
            for (size_t i = 0; i < layout.paths.size(); i++)
                for (const auto& tile : RunTiles(layout.paths[i]))
                    occupant.emplace(Key(tile), IndexPath("$.paths", i));
            return occupant;
        }

        Occupants OtherOccupants(const ParkLayout& layout, const std::map<int64_t, size_t>& owner)
        {
            Occupants occupant;
            for (const auto& entrance : layout.entrances)
                occupant.emplace(Key(entrance.tile), entrance.path);
            for (size_t i = 0; i < layout.shops.size(); i++)
                occupant.emplace(Key(layout.shops[i].tile), IndexPath("$.shops", i));
            for (const auto& [key, penIndex] : owner)
                occupant.emplace(key, PenPath(penIndex));
            for (size_t i = 0; i < layout.water.size(); i++)
                for (const auto& tile : WaterTiles(layout.water[i], layout.width, layout.height))
                    occupant.emplace(Key(tile), IndexPath("$.water", i));
            return occupant;
        }

        TileSet MoatTiles(const ParkLayout& layout)
        {
            TileSet tiles;
            for (const auto& moat : layout.moats)
                for (const auto& tile : PenTiles(moat.rects))
                    tiles.insert(Key(tile));
            return tiles;
        }

        // ---- houses ----
        bool IsFlatAt(const ParkLayout& layout, const TileCoordsXY& tile, int32_t height)
        {
            return layout.settledTerrain.height.contains(tile) && layout.settledTerrain.height.at(tile) == height
                && layout.settledTerrain.slopeAt(tile) == kTileSlopeFlat;
        }

        bool IsInsideMap(const ParkLayout& layout, const TileCoordsXY& tile)
        {
            return tile.x >= 1 && tile.y >= 1 && tile.x <= layout.width - 2 && tile.y <= layout.height - 2;
        }

        void CheckHouseGround(const ParkLayout& layout, const LayoutHouse& house, size_t index, ErrorSink& errors)
        {
            const auto path = HousePath(index) + ".tile";
            const auto footprint = HouseFootprint(house);
            const auto doors = DoorsOf(house);
            std::vector<TileCoordsXY> tiles = footprint;
            tiles.push_back(doors.entrance);
            tiles.push_back(doors.exit);
            const auto outside = std::find_if(tiles.begin(), tiles.end(), [&](const TileCoordsXY& t) { return !IsInsideMap(layout, t); });
            if (outside != tiles.end())
            {
                errors.add(path, "the house, its entrance and its exit must stand inside the map, but tile " + TileName(*outside) + " does not");
                return;
            }
            const auto height = layout.settledTerrain.height.at(footprint.front());
            const auto uneven = std::find_if(tiles.begin(), tiles.end(), [&](const TileCoordsXY& t) { return !IsFlatAt(layout, t, height); });
            if (uneven != tiles.end())
                errors.add(
                    path,
                    "the house needs flat ground at one height under its 3x3 footprint, its entrance and its exit, but tile "
                        + TileName(*uneven) + " is not");
        }

        // M28 (D-3763): the game refuses a ride name another ride has, so two houses may not share one. The later house is
        // blamed. Names compare exactly, as the game's own check does.
        void CheckHouseNames(const ParkLayout& layout, ErrorSink& errors)
        {
            std::map<std::string, size_t> firstWith;
            for (size_t i = 0; i < layout.houses.size(); i++)
            {
                const auto& name = layout.houses[i].name;
                if (!name.has_value())
                    continue;
                const auto [first, isNew] = firstWith.emplace(*name, i);
                if (!isNew)
                    errors.add(
                        HousePath(i) + ".name",
                        "the name \"" + *name + "\" is already the name of " + HousePath(first->second) + ".name");
            }
        }

        void CheckHouseOverlaps(
            const ParkLayout& layout, const std::map<int64_t, size_t>& owner, const Occupants& paths, ErrorSink& errors)
        {
            const auto others = OtherOccupants(layout, owner);
            const auto moats = MoatTiles(layout);
            std::map<int64_t, size_t> houseTiles;
            for (size_t i = 0; i < layout.houses.size(); i++)
            {
                const auto& house = layout.houses[i];
                const auto path = HousePath(i) + ".tile";
                const auto doors = DoorsOf(house);
                auto footprint = HouseFootprint(house);
                std::vector<TileCoordsXY> tiles = footprint;
                tiles.push_back(doors.entrance);
                tiles.push_back(doors.exit);
                bool isReported = false;
                for (const auto& tile : tiles)
                {
                    const auto key = Key(tile);
                    std::string user;
                    if (const auto it = others.find(key); it != others.end())
                        user = it->second;
                    else if (const auto pathIt = paths.find(key); pathIt != paths.end())
                        user = pathIt->second;
                    else if (moats.contains(key))
                        user = "a moat";
                    else if (const auto houseIt = houseTiles.find(key); houseIt != houseTiles.end())
                        user = HousePath(houseIt->second);
                    if (!user.empty() && !isReported)
                    {
                        errors.add(path, "tile " + TileName(tile) + " is already used by " + user);
                        isReported = true;
                    }
                }
                for (const auto& tile : tiles)
                    houseTiles.emplace(Key(tile), i);
            }
        }

        // A guest walks from the path in front of the entrance in, and out of the exit onto the path in front of it.
        void CheckHouseDoorsHavePaths(const ParkLayout& layout, const Occupants& paths, ErrorSink& errors)
        {
            for (size_t i = 0; i < layout.houses.size(); i++)
            {
                const auto& house = layout.houses[i];
                const auto doors = DoorsOf(house);
                const std::array<std::pair<const char*, TileCoordsXY>, 2> sides{ {
                    { "entrance", doors.entrance }, { "exit", doors.exit } } };
                for (const auto& [name, tile] : sides)
                {
                    const auto front = Across(tile, house.facing);
                    if (!paths.contains(Key(front)))
                        errors.add(
                            HousePath(i),
                            std::string("the ") + name + " at tile " + TileName(tile) + " needs a path in front of it at tile "
                                + TileName(front));
                }
            }
        }

        // ---- moats ----
        void CheckMoatOverlaps(
            const ParkLayout& layout, const std::map<int64_t, size_t>& owner, const Occupants& paths, ErrorSink& errors)
        {
            auto occupant = OtherOccupants(layout, owner);
            for (const auto& [key, user] : paths)
                occupant.emplace(key, user);
            for (size_t h = 0; h < layout.houses.size(); h++)
            {
                const auto doors = DoorsOf(layout.houses[h]);
                for (const auto& tile : HouseFootprint(layout.houses[h]))
                    occupant.emplace(Key(tile), HousePath(h));
                occupant.emplace(Key(doors.entrance), HousePath(h));
                occupant.emplace(Key(doors.exit), HousePath(h));
            }
            for (size_t m = 0; m < layout.moats.size(); m++)
            {
                for (size_t r = 0; r < layout.moats[m].rects.size(); r++)
                {
                    const auto rectTiles = PenTiles({ layout.moats[m].rects[r] });
                    for (const auto& tile : rectTiles)
                    {
                        const auto it = occupant.find(Key(tile));
                        if (it == occupant.end())
                            continue;
                        errors.add(
                            IndexPath(MoatPath(m) + ".rects", r), "tile " + TileName(tile) + " is already used by " + it->second);
                        break;
                    }
                    // Claim the tiles so a later moat that overlaps this one is named.
                    for (const auto& tile : rectTiles)
                        occupant.emplace(Key(tile), MoatPath(m));
                }
            }
        }

        // The ground across the moat from every tile of it: the trench has to be two steps below the bank on every side,
        // pen side and far side alike, and a water moat's surface has to stay at or below the bank.
        void CheckMoatBanks(const ParkLayout& layout, ErrorSink& errors)
        {
            const auto moatTiles = MoatTiles(layout);
            for (size_t m = 0; m < layout.moats.size(); m++)
            {
                const auto& moat = layout.moats[m];
                bool isReported = false;
                for (const auto& tile : PenTiles(moat.rects))
                {
                    if (!layout.settledTerrain.height.contains(tile))
                        continue;
                    const auto floor = EdgeCorner(layout.settledTerrain, tile, 0, true);
                    for (Direction edge = 0; edge < 4 && !isReported; edge++)
                    {
                        const auto bank = Across(tile, edge);
                        if (moatTiles.contains(Key(bank)) || !layout.settledTerrain.height.contains(bank))
                            continue;
                        const auto bankLow = EdgeCorner(layout.settledTerrain, bank, (edge + 2) % 4, false);
                        if (moat.kind == MoatKind::water && bankLow < moat.level)
                        {
                            errors.add(
                                MoatPath(m),
                                "the water at level " + std::to_string(moat.level) + " stands above the bank at tile "
                                    + TileName(bank) + " (its edge is at " + std::to_string(bankLow) + ")");
                            isReported = true;
                        }
                        else if (bankLow - floor < kMoatMinDropUnits)
                        {
                            errors.add(
                                MoatPath(m),
                                "the ground across the moat at tile " + TileName(bank) + " is only "
                                    + std::to_string((bankLow - floor) / kLandStep)
                                    + " steps above the moat floor; a moat needs at least 2 on every side");
                            isReported = true;
                        }
                    }
                    if (isReported)
                        break;
                }
            }
        }

        // ---- pens beside moats ----
        struct MoatView
        {
            bool isViewable{};
            int32_t widestToAPath{};
        };

        // Whether guests can see the pen across a moat: from some moat edge, a straight run of at most kMoatViewReach moat
        // tiles ends on a path (D-3740).
        MoatView ViewOfPen(const std::vector<PenEdge>& moatEdges, const TileSet& moatTiles, const Occupants& paths)
        {
            MoatView view;
            for (const auto& penEdge : moatEdges)
            {
                int32_t run = 0;
                auto tile = Across(penEdge.tile, penEdge.edge);
                while (moatTiles.contains(Key(tile)) && run < kMaxMoatRun)
                {
                    run++;
                    tile = Across(tile, penEdge.edge);
                }
                if (!paths.contains(Key(tile)))
                    continue;
                if (run <= kMoatViewReach)
                    view.isViewable = true;
                else
                    view.widestToAPath = std::max(view.widestToAPath, run);
            }
            return view;
        }

        void CheckMoatPenGate(
            const LayoutPen& pen, size_t index, const TileSet& moatTiles, const Occupants& paths, ErrorSink& errors)
        {
            const auto path = PenPath(index);
            if (!pen.gate.has_value())
            {
                errors.add(path, "a pen with a moat keeps a fenced side with a gate that opens onto a path, so keepers can feed it; this pen has no gate");
                return;
            }
            const auto across = Across(pen.gate->tile, pen.gate->edge);
            if (moatTiles.contains(Key(across)))
                errors.add(path + ".gate", "the gate's edge faces a moat; a keeper's gate belongs on a fenced side");
            else if (!paths.contains(Key(across)))
                errors.add(path + ".gate", "the gate must open onto a path tile, but tile " + TileName(across) + " is not one");
        }

        void CheckPoolsKeepFromMoatWater(const LayoutPen& pen, size_t index, const ParkLayout& layout, ErrorSink& errors)
        {
            if (!pen.pool.has_value())
                return;
            TileSet water;
            for (const auto& moat : layout.moats)
                if (moat.kind == MoatKind::water)
                    for (const auto& tile : PenTiles(moat.rects))
                        water.insert(Key(tile));
            for (const auto& tile : PenTiles(pen.pool->rects))
            {
                for (int32_t dy = -1; dy <= 1; dy++)
                {
                    for (int32_t dx = -1; dx <= 1; dx++)
                    {
                        if (!water.contains(Key({ tile.x + dx, tile.y + dy })))
                            continue;
                        errors.add(
                            PenPath(index) + ".pool",
                            "the pool at tile " + TileName(tile) + " touches the moat water at tile "
                                + TileName({ tile.x + dx, tile.y + dy }) + "; keep it one tile in from the moat");
                        return;
                    }
                }
            }
        }

        std::vector<PenEdge> MoatEdgesIn(const TileSet& moatTiles, const LayoutPen& pen)
        {
            std::vector<PenEdge> edges;
            if (moatTiles.empty())
                return edges;
            for (const auto& edge : PenBoundaryEdges(PenTiles(pen.rects)))
                if (moatTiles.contains(Key(Across(edge.tile, edge.edge))))
                    edges.push_back(edge);
            return edges;
        }

        void CheckMoatPens(const ParkLayout& layout, const Occupants& paths, ErrorSink& errors)
        {
            const auto moatTiles = MoatTiles(layout);
            for (size_t i = 0; i < layout.pens.size(); i++)
            {
                const auto& pen = layout.pens[i];
                // Whatever pen holds the pool, even one with no moat edge: a pool may touch the water at a corner.
                CheckPoolsKeepFromMoatWater(pen, i, layout, errors);
                const auto moatEdges = MoatEdgesIn(moatTiles, pen);
                if (moatEdges.empty())
                    continue;
                CheckMoatPenGate(pen, i, moatTiles, paths, errors);
                const auto view = ViewOfPen(moatEdges, moatTiles, paths);
                if (view.isViewable)
                    continue;
                if (view.widestToAPath > 0)
                    errors.add(
                        PenPath(i),
                        "the moat is " + std::to_string(view.widestToAPath) + " tiles wide between the pen and its path; guests see across at most "
                            + std::to_string(kMoatViewReach) + " (the view reach)");
                else
                    errors.add(PenPath(i), "no path stands within " + std::to_string(kMoatViewReach) + " moat tiles of the pen's moat edges, so guests cannot see the pen");
            }
        }
    } // namespace

    TileCoordsXY Across(const TileCoordsXY& tile, Direction edge)
    {
        return { tile.x + kStep[edge].x, tile.y + kStep[edge].y };
    }

    std::vector<TileCoordsXY> RunTiles(const LayoutPath& path)
    {
        const TileCoordsXY step{ (path.to.x > path.from.x) - (path.to.x < path.from.x), (path.to.y > path.from.y) - (path.to.y < path.from.y) };
        const auto length = std::max(std::abs(path.to.x - path.from.x), std::abs(path.to.y - path.from.y));
        std::vector<TileCoordsXY> tiles;
        for (int32_t i = 0; i <= length; i++)
            tiles.emplace_back(path.from.x + step.x * i, path.from.y + step.y * i);
        return tiles;
    }

    bool IsNetPen(const LayoutPen& pen)
    {
        return pen.barrier == kLayoutNetBarrierObject;
    }

    std::vector<TileCoordsXY> HouseFootprint(const LayoutHouse& house)
    {
        std::vector<TileCoordsXY> tiles;
        for (int32_t dy = 0; dy < kHouseSide; dy++)
            for (int32_t dx = 0; dx < kHouseSide; dx++)
                tiles.emplace_back(house.tile.x + dx, house.tile.y + dy);
        return tiles;
    }

    HouseDoors DoorsOf(const LayoutHouse& house)
    {
        const auto outward = kStep[house.facing];
        const auto along = kStep[(house.facing + 1) % 4];
        const TileCoordsXY frontCentre{ house.tile.x + 1 + 2 * outward.x, house.tile.y + 1 + 2 * outward.y };
        return { { frontCentre.x + along.x, frontCentre.y + along.y }, { frontCentre.x - along.x, frontCentre.y - along.y } };
    }

    std::vector<PenEdge> MoatEdges(const ParkLayout& layout, const LayoutPen& pen)
    {
        return MoatEdgesIn(MoatTiles(layout), pen);
    }

    std::vector<PenEdge> NetCrossings(const ParkLayout& layout, const LayoutPen& pen)
    {
        std::vector<PenEdge> crossings;
        if (!IsNetPen(pen))
            return crossings;
        const auto paths = PathOccupants(layout);
        const auto tiles = PenTiles(pen.rects);
        for (const auto& edge : PenBoundaryEdges(tiles))
            if (paths.contains(Key(edge.tile)) && paths.contains(Key(Across(edge.tile, edge.edge))))
                crossings.push_back(edge);
        return crossings;
    }

    void ValidateExhibits(const ParkLayout& layout, const std::map<int64_t, size_t>& owner, ErrorSink& errors)
    {
        const auto paths = PathOccupants(layout);
        for (size_t i = 0; i < layout.houses.size(); i++)
            CheckHouseGround(layout, layout.houses[i], i, errors);
        CheckHouseNames(layout, errors);
        CheckHouseOverlaps(layout, owner, paths, errors);
        CheckHouseDoorsHavePaths(layout, paths, errors);
        CheckMoatOverlaps(layout, owner, paths, errors);
        CheckMoatBanks(layout, errors);
        CheckMoatPens(layout, paths, errors);
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
