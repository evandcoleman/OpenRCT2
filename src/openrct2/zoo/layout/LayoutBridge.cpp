/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M29 (D-3776): the checks for bridge decks. A deck is flat at its stated height, a step above whatever is under it, with a
// path to land on at each end.

#include "../../world/Map.h"
#include "../../world/tile_element/Slope.h"
#include "LayoutInternal.h"

#include <algorithm>
#include <array>
#include <map>
#include <optional>

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        constexpr int32_t kLandStep = 2;
        constexpr int32_t kPathClearanceUnits = 4; // kPathClearance (4 * kCoordsZStep) in land-height units

        int64_t Key(const TileCoordsXY& tile)
        {
            return (static_cast<int64_t>(tile.y) << 32) | static_cast<uint32_t>(tile.x);
        }

        // Direction: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
        Direction DirectionOf(const TileCoordsXY& step)
        {
            if (step.x != 0)
                return step.x < 0 ? 0 : 2;
            return step.y > 0 ? 1 : 3;
        }

        TileCoordsXY Opposite(const TileCoordsXY& step)
        {
            return { -step.x, -step.y };
        }

        // What shares the ground with a deck: things a deck may not pass over, by tile.
        using Occupants = std::map<int64_t, std::string>;

        Occupants DeckBlockers(const ParkLayout& layout, const std::map<int64_t, size_t>& owner)
        {
            Occupants blockers;
            for (const auto& entrance : layout.entrances)
                blockers.emplace(Key(entrance.tile), entrance.path);
            for (size_t i = 0; i < layout.shops.size(); i++)
                blockers.emplace(Key(layout.shops[i].tile), IndexPath("$.shops", i));
            for (size_t i = 0; i < layout.houses.size(); i++)
                for (const auto& tile : HouseFootprint(layout.houses[i]))
                    blockers.emplace(Key(tile), IndexPath("$.houses", i));
            for (const auto& [key, penIndex] : owner)
                blockers.emplace(key, IndexPath("$.pens", penIndex));
            return blockers;
        }

        // The highest water surface over each tile that holds any.
        std::map<int64_t, int32_t> WaterLevels(const ParkLayout& layout)
        {
            std::map<int64_t, int32_t> levels;
            const auto raise = [&](const TileCoordsXY& tile, int32_t level) {
                auto [it, isNew] = levels.emplace(Key(tile), level);
                if (!isNew)
                    it->second = std::max(it->second, level);
            };
            for (const auto& body : layout.water)
                for (const auto& tile : WaterTiles(body, layout.width, layout.height))
                    raise(tile, body.level);
            for (const auto& moat : layout.moats)
                if (moat.kind == MoatKind::water)
                    for (const auto& tile : PenTiles(moat.rects))
                        raise(tile, moat.level);
            return levels;
        }

        int32_t HighestCorner(const ParkLayout& layout, const TileCoordsXY& tile)
        {
            const auto base = layout.settledTerrain.height.at(tile);
            const auto slope = layout.settledTerrain.slopeAt(tile);
            int32_t highest = 0;
            for (int32_t corner = 0; corner < 4; corner++)
                highest = std::max<int32_t>(highest, MapGetCornerHeight(base, slope, corner));
            return highest;
        }

        // ---- the deck ----
        void CheckDeckBlockers(
            const std::string& path, const std::vector<TileCoordsXY>& tiles, const Occupants& blockers, ErrorSink& errors)
        {
            for (const auto& tile : tiles)
            {
                if (const auto it = blockers.find(Key(tile)); it != blockers.end())
                {
                    errors.add(path, "the deck crosses " + it->second + " at tile " + TileName(tile));
                    return;
                }
            }
        }

        void CheckDeckClearance(
            const std::string& path, const std::vector<TileCoordsXY>& tiles, int32_t deck, const ParkLayout& layout, ErrorSink& errors)
        {
            const auto isBlocked = [&](const TileCoordsXY& tile) { return HighestCorner(layout, tile) > deck - kLandStep; };
            const auto blocked = std::find_if(tiles.begin(), tiles.end(), isBlocked);
            if (blocked == tiles.end())
                return;
            if (std::all_of(tiles.begin(), tiles.end(), isBlocked))
            {
                errors.add(path, "the bridge never leaves the ground: every deck tile has ground at or near height " + std::to_string(deck) + "; use a plain path");
                return;
            }
            errors.add(
                path,
                "the deck at tile " + TileName(*blocked) + " has no clearance: the ground there rises to "
                    + std::to_string(HighestCorner(layout, *blocked)) + " and the deck at " + std::to_string(deck)
                    + " needs it at " + std::to_string(deck - kLandStep) + " or lower (one step of clearance)");
        }

        void CheckDeckWater(
            const std::string& path, const std::vector<TileCoordsXY>& tiles, int32_t deck, const std::map<int64_t, int32_t>& levels,
            ErrorSink& errors)
        {
            for (const auto& tile : tiles)
            {
                const auto it = levels.find(Key(tile));
                if (it == levels.end() || it->second <= deck - kLandStep)
                    continue;
                errors.add(
                    path,
                    "the water at tile " + TileName(tile) + " is at level " + std::to_string(it->second)
                        + ", which is not a step under the deck at " + std::to_string(deck));
                return;
            }
        }

        // ---- other paths ----
        // The top of the ground path piece on `tile`: its own height on flat ground, one step more on a ramp or a raised corner.
        int32_t GroundPathTop(const ParkLayout& layout, const TileCoordsXY& tile)
        {
            const int32_t base = layout.settledTerrain.height.at(tile);
            return layout.settledTerrain.slopeAt(tile) == kTileSlopeFlat ? base : base + kLandStep;
        }

        // A deck and another path on the same tile need kPathClearance between them, or FootpathPlaceAction refuses the
        // deck. Two decks are checked once, from the lower index.
        void CheckDeckAgainstPaths(
            const std::string& path, size_t index, const std::vector<TileCoordsXY>& tiles, const ParkLayout& layout, ErrorSink& errors)
        {
            const int32_t deck = layout.paths[index].bridge->height;
            for (size_t j = 0; j < layout.paths.size(); j++)
            {
                const auto& other = layout.paths[j];
                if (j == index || (other.bridge.has_value() && j < index))
                    continue;
                for (const auto& tile : RunTiles(other))
                {
                    if (std::find(tiles.begin(), tiles.end(), tile) == tiles.end())
                        continue;
                    const int32_t otherTop = other.bridge.has_value() ? other.bridge->height : GroundPathTop(layout, tile);
                    const bool isClear = deck >= otherTop + kPathClearanceUnits
                        || (other.bridge.has_value() && otherTop >= deck + kPathClearanceUnits);
                    if (isClear)
                        continue;
                    errors.add(
                        path,
                        "the deck at height " + std::to_string(deck) + " shares tile " + TileName(tile) + " with "
                            + IndexPath("$.paths", j) + ", which is at height " + std::to_string(otherTop) + "; the two need "
                            + std::to_string(kPathClearanceUnits) + " units between them");
                    break;
                }
            }
        }

        // ---- the landings ----
        // The height range a guest on the ground path piece at `tile` can step onto the deck from, when the deck is toward
        // `toDeck`: a flat piece at its own height, a piece the engine lays one step up on a raised corner, or a ramp whose
        // high end faces the deck. Nothing when the ground is not one of those.
        std::optional<int32_t> GroundLandingHeight(const ParkLayout& layout, const TileCoordsXY& tile, Direction toDeck)
        {
            const int32_t base = layout.settledTerrain.height.at(tile);
            const uint8_t slope = layout.settledTerrain.slopeAt(tile);
            if ((slope & kTileSlopeDiagonalFlag) != 0)
                return std::nullopt;
            switch (slope & kTileSlopeRaisedCornersMask)
            {
                case kTileSlopeFlat:
                    return base;
                case kTileSlopeNCornerDown:
                case kTileSlopeECornerDown:
                case kTileSlopeSCornerDown:
                case kTileSlopeWCornerDown:
                    return base + kLandStep; // the engine lays a flat path one step up
                // The ramps, with the direction each climbs (the engine's kDefaultPathSlope).
                case kTileSlopeNESideUp:
                    return toDeck == 2 ? std::optional(base + kLandStep) : std::nullopt;
                case kTileSlopeSESideUp:
                    return toDeck == 3 ? std::optional(base + kLandStep) : std::nullopt;
                case kTileSlopeNWSideUp:
                    return toDeck == 1 ? std::optional(base + kLandStep) : std::nullopt;
                case kTileSlopeSWSideUp:
                    return toDeck == 0 ? std::optional(base + kLandStep) : std::nullopt;
                default:
                    return std::nullopt;
            }
        }

        // Why `tile` is not a landing for a deck at `deck` (empty when it is one).
        std::string LandingProblem(
            const ParkLayout& layout, size_t bridgeIndex, const TileCoordsXY& tile, Direction toDeck, int32_t deck)
        {
            std::string problem = "no other path covers it";
            for (size_t j = 0; j < layout.paths.size(); j++)
            {
                const auto& other = layout.paths[j];
                if (j == bridgeIndex)
                    continue;
                const auto tiles = RunTiles(other);
                if (std::find(tiles.begin(), tiles.end(), tile) == tiles.end())
                    continue;
                const auto height = other.bridge.has_value() ? std::optional(other.bridge->height)
                                                             : GroundLandingHeight(layout, tile, toDeck);
                if (height == deck)
                    return {};
                problem = height.has_value() ? "the path there is at height " + std::to_string(*height) + ", not " + std::to_string(deck)
                                             : "the ground there is not flat or a ramp up to the deck";
            }
            return problem;
        }

        struct LandingEnd
        {
            const char* name;
            TileCoordsXY tile;
            Direction toDeck;
        };

        // The two tiles one step past the deck's ends, with the way a guest on each walks onto the deck.
        std::array<LandingEnd, 2> LandingEnds(const LayoutPath& path, const TileCoordsXY& step)
        {
            const auto back = Opposite(step);
            return { { { "from", { path.from.x + back.x, path.from.y + back.y }, DirectionOf(step) },
                       { "to", { path.to.x + step.x, path.to.y + step.y }, DirectionOf(back) } } };
        }

        // The run's direction. A one-tile deck has none, so it takes the axis whose two landings both work (x first).
        TileCoordsXY DeckStep(const ParkLayout& layout, size_t index)
        {
            const auto& path = layout.paths[index];
            if (path.from != path.to)
                return { (path.to.x > path.from.x) - (path.to.x < path.from.x), (path.to.y > path.from.y) - (path.to.y < path.from.y) };
            for (const TileCoordsXY step : { TileCoordsXY{ 1, 0 }, TileCoordsXY{ 0, 1 } })
            {
                const auto ends = LandingEnds(path, step);
                if (std::all_of(ends.begin(), ends.end(), [&](const LandingEnd& end) {
                        return LandingProblem(layout, index, end.tile, end.toDeck, path.bridge->height).empty();
                    }))
                    return step;
            }
            return { 1, 0 };
        }

        void CheckLandings(const std::string& path, const ParkLayout& layout, size_t index, ErrorSink& errors)
        {
            const auto& bridge = layout.paths[index];
            for (const auto& end : LandingEnds(bridge, DeckStep(layout, index)))
            {
                const auto problem = LandingProblem(layout, index, end.tile, end.toDeck, bridge.bridge->height);
                if (!problem.empty())
                    errors.add(path, std::string("no landing at the ") + end.name + " end (tile " + TileName(end.tile) + "): " + problem);
            }
        }
    } // namespace

    void CheckBridges(const ParkLayout& layout, const std::map<int64_t, size_t>& owner, ErrorSink& errors)
    {
        const auto blockers = DeckBlockers(layout, owner);
        const auto levels = WaterLevels(layout);
        for (size_t i = 0; i < layout.paths.size(); i++)
        {
            if (!layout.paths[i].bridge.has_value())
                continue;
            const auto path = IndexPath("$.paths", i) + ".bridge";
            const auto tiles = RunTiles(layout.paths[i]);
            const int32_t deck = layout.paths[i].bridge->height;
            CheckDeckBlockers(path, tiles, blockers, errors);
            CheckDeckClearance(path, tiles, deck, layout, errors);
            CheckDeckWater(path, tiles, deck, levels, errors);
            CheckDeckAgainstPaths(path, i, tiles, layout, errors);
            CheckLandings(path, layout, i, errors);
        }
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
