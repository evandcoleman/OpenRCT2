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

#include <algorithm>
#include <array>
#include <map>
#include <set>

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        int64_t Key(const TileCoordsXY& tile)
        {
            return (static_cast<int64_t>(tile.y) << 32) | static_cast<uint32_t>(tile.x);
        }

        bool Contains(const TileRect& rect, const TileCoordsXY& tile)
        {
            return tile.x >= rect.x0 && tile.x <= rect.x1 && tile.y >= rect.y0 && tile.y <= rect.y1;
        }

        std::string RectPath(size_t index)
        {
            return IndexPath("$.footprints", index) + ".rect";
        }

        // What stands on each tile a footprint may not cover, by tile: the JSON path of the element that holds it.
        std::map<int64_t, std::string> Occupants(const ParkLayout& layout)
        {
            std::map<int64_t, std::string> occupant;
            const auto add = [&](const std::string& path, const std::vector<TileCoordsXY>& tiles) {
                for (const auto& tile : tiles)
                    occupant.emplace(Key(tile), path);
            };
            for (size_t i = 0; i < layout.paths.size(); i++)
                add(IndexPath("$.paths", i), RunTiles(layout.paths[i]));
            for (size_t i = 0; i < layout.pens.size(); i++)
                add(IndexPath("$.pens", i), PenTiles(layout.pens[i].rects));
            for (size_t i = 0; i < layout.moats.size(); i++)
                add(IndexPath("$.moats", i), PenTiles(layout.moats[i].rects));
            for (size_t i = 0; i < layout.shops.size(); i++)
                add(IndexPath("$.shops", i), { layout.shops[i].tile });
            for (size_t i = 0; i < layout.scenery.size(); i++)
                add(IndexPath("$.scenery", i), { layout.scenery[i].tile });
            for (size_t i = 0; i < layout.peepSpawns.size(); i++)
                add(IndexPath("$.peepSpawns", i), { layout.peepSpawns[i].tile });
            for (const auto& entrance : layout.entrances)
                add(entrance.path, EntranceTiles(entrance));
            for (size_t i = 0; i < layout.water.size(); i++)
            {
                std::vector<TileCoordsXY> flooded;
                for (const auto& tile : WaterTiles(layout.water[i], layout.width, layout.height))
                    if (layout.settledTerrain.height.at(tile) < layout.water[i].level)
                        flooded.push_back(tile);
                add(IndexPath("$.water", i), flooded);
            }
            return occupant;
        }

        // One level pad: every tile flat, all at the first tile's height, so a piece does not float or sink.
        void CheckLevel(const ParkLayout& layout, const TileRect& rect, const std::string& path, ErrorSink& errors)
        {
            const auto tiles = PenTiles({ rect });
            const auto height = layout.settledTerrain.height.at(tiles.front());
            for (const auto& tile : tiles)
            {
                if (layout.settledTerrain.slopeAt(tile) != kTileSlopeFlat)
                {
                    errors.add(path, "the footprint must be level, but tile " + TileName(tile) + " is sloped");
                    return;
                }
                if (layout.settledTerrain.height.at(tile) != height)
                {
                    errors.add(
                        path,
                        "the footprint must be level, but tile " + TileName(tile) + " is at height "
                            + std::to_string(layout.settledTerrain.height.at(tile)) + ", not " + std::to_string(height));
                    return;
                }
            }
        }

        void CheckClear(
            const std::map<int64_t, std::string>& occupant, const TileRect& rect, const std::string& path, ErrorSink& errors)
        {
            std::set<std::string> reported;
            for (const auto& tile : PenTiles({ rect }))
                if (const auto it = occupant.find(Key(tile)); it != occupant.end() && reported.insert(it->second).second)
                    errors.add(path, "the footprint holds " + it->second + " at tile " + TileName(tile));
        }

        void CheckOwned(const ParkLayout& layout, const TileRect& rect, const std::string& path, ErrorSink& errors)
        {
            const auto isUnowned = [&](const TileCoordsXY& tile) {
                return !layout.ownAll
                    || std::any_of(layout.unown.begin(), layout.unown.end(), [&](const TileRect& r) { return Contains(r, tile); });
            };
            for (const auto& tile : PenTiles({ rect }))
                if (isUnowned(tile))
                {
                    errors.add(path, "the footprint stands on land the park does not own, at tile " + TileName(tile));
                    return;
                }
        }

        // A house inside a footprint is carved out of it, but its entrance and exit have to be reachable from outside.
        void CheckHouseDoors(const ParkLayout& layout, const TileRect& rect, const std::string& path, ErrorSink& errors)
        {
            for (size_t i = 0; i < layout.houses.size(); i++)
            {
                const auto doors = DoorsOf(layout.houses[i]);
                for (const auto& tile : { doors.entrance, doors.exit })
                    if (Contains(rect, tile))
                    {
                        errors.add(
                            path,
                            "the entrance or exit of " + IndexPath("$.houses", i) + " (tile " + TileName(tile)
                                + ") is inside the footprint; a house's doors must be outside it");
                        break;
                    }
            }
        }

        void CheckOverlap(const ParkLayout& layout, size_t index, ErrorSink& errors)
        {
            const auto& rect = layout.footprints[index].rect;
            for (size_t other = 0; other < index; other++)
            {
                const auto& o = layout.footprints[other].rect;
                if (rect.x0 <= o.x1 && o.x0 <= rect.x1 && rect.y0 <= o.y1 && o.y0 <= rect.y1)
                {
                    errors.add(RectPath(index), "the footprint overlaps " + IndexPath("$.footprints", other));
                    return;
                }
            }
        }

        constexpr int64_t kMaxColourIndex = 31; // RCT2 colour indices run 0..31
        constexpr size_t kColourCount = 3;

        // The key `key` is [primary, secondary, tertiary], each an RCT2 colour index.
        std::optional<std::array<uint8_t, 3>> ReadColours(ObjectReader& reader, std::string_view key)
        {
            const auto* value = reader.get(key);
            if (value == nullptr)
                return std::nullopt;
            const auto path = reader.pathOf(key);
            if (!value->is_array() || value->size() != kColourCount)
            {
                reader.errors().add(path, "expected three colour indices: [primary, secondary, tertiary]");
                return std::nullopt;
            }
            std::array<uint8_t, 3> colours{};
            for (size_t i = 0; i < kColourCount; i++)
            {
                const auto& item = (*value)[i];
                if (!item.is_number_integer() || item.get<int64_t>() < 0 || item.get<int64_t>() > kMaxColourIndex)
                {
                    reader.errors().add(IndexPath(path, i), "expected a colour index from 0 to " + std::to_string(kMaxColourIndex));
                    return std::nullopt;
                }
                colours[i] = static_cast<uint8_t>(item.get<int64_t>());
            }
            return colours;
        }
    } // namespace

    std::optional<LayoutFootprint> ParseFootprint(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
    {
        ObjectReader reader(json, path, errors);
        const auto* rectValue = reader.get("rect", true);
        const auto rect = rectValue != nullptr ? ReadRect(*rectValue, reader.pathOf("rect"), map, errors) : std::nullopt;
        auto pieces = ReadStringList(reader.get("pieces", true), reader.pathOf("pieces"), errors);
        if (reader.has("pieces") && pieces.empty())
            errors.add(reader.pathOf("pieces"), "a footprint needs at least one piece");
        const auto wall = reader.string("wall");
        const auto facing = reader.choice("facing", DirectionNames());
        const auto colours = ReadColours(reader, "colours");
        const auto wallColours = ReadColours(reader, "wallColours");
        reader.finish();
        if (!reader.isValid() || !rect || pieces.empty() || (reader.has("wall") && !wall)
            || (reader.has("colours") && !colours) || (reader.has("wallColours") && !wallColours))
            return std::nullopt;
        return LayoutFootprint{ *rect, std::move(pieces), wall.value_or(""), static_cast<Direction>(facing.value_or(0)),
                                colours, wallColours };
    }

    void ValidateFootprints(const ParkLayout& layout, ErrorSink& errors)
    {
        if (layout.footprints.empty())
            return;
        const auto occupant = Occupants(layout);
        for (size_t i = 0; i < layout.footprints.size(); i++)
        {
            const auto& rect = layout.footprints[i].rect;
            const auto path = RectPath(i);
            CheckLevel(layout, rect, path, errors);
            CheckClear(occupant, rect, path, errors);
            CheckOwned(layout, rect, path, errors);
            CheckHouseDoors(layout, rect, path, errors);
            CheckOverlap(layout, i, errors);
        }
    }

    FootprintPlan PlanLayoutFootprint(
        const ParkLayout& layout, const LayoutFootprint& footprint, std::span<const FootprintShape> pieces)
    {
        std::vector<TileCoordsXY> carved;
        for (const auto& house : layout.houses)
            for (const auto& tile : HouseFootprint(house))
                if (Contains(footprint.rect, tile))
                    carved.push_back(tile);
        return PlanFootprint(footprint.rect, carved, pieces, footprint.facing);
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
