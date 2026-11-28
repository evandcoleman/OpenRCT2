/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M29 (D-3774, D-3775): water bodies as rects and polygons, and the tiles they cover.

#include "LayoutInternal.h"
#include "Raster.h"

#include <algorithm>
#include <cstdlib>

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        constexpr int64_t kCoordinateLimit = 1 << 20;
        constexpr size_t kMinPolygonVertices = 3;
        constexpr size_t kMaxPolygonVertices = 4096;
        constexpr size_t kMaxPolygonsPerBody = 64;

        // A polygon vertex is a tile corner, so it may lie on the far edge of the map (x = width) and on the near one (0).
        std::optional<TileCoordsXY> ReadVertex(const json_t& value, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            if (!value.is_array() || value.size() != 2 || !value[0].is_number_integer() || !value[1].is_number_integer())
            {
                errors.add(path, "expected a vertex as [x, y]");
                return std::nullopt;
            }
            if (std::abs(value[0].get<int64_t>()) > kCoordinateLimit || std::abs(value[1].get<int64_t>()) > kCoordinateLimit)
            {
                errors.add(path, "a vertex coordinate is out of range (at most " + std::to_string(kCoordinateLimit) + " either way)");
                return std::nullopt;
            }
            const auto x = value[0].get<int64_t>();
            const auto y = value[1].get<int64_t>();
            if (map.isKnown && (x < 0 || y < 0 || x > map.width || y > map.height))
            {
                errors.add(
                    path,
                    "vertex " + std::to_string(x) + "," + std::to_string(y) + " is off the map (corners run 0.." + std::to_string(map.width)
                        + " by 0.." + std::to_string(map.height) + ")");
                return std::nullopt;
            }
            return TileCoordsXY{ static_cast<int32_t>(x), static_cast<int32_t>(y) };
        }

        std::optional<std::vector<TileCoordsXY>> ReadPolygon(
            const json_t& value, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            if (!value.is_array())
            {
                errors.add(path, "expected a polygon as a list of [x, y] vertices");
                return std::nullopt;
            }
            if (value.size() < kMinPolygonVertices)
            {
                errors.add(path, "a polygon needs at least " + std::to_string(kMinPolygonVertices) + " vertices");
                return std::nullopt;
            }
            if (value.size() > kMaxPolygonVertices)
            {
                errors.add(path, "a polygon holds at most " + std::to_string(kMaxPolygonVertices) + " vertices");
                return std::nullopt;
            }
            std::vector<TileCoordsXY> ring;
            bool isValid = true;
            for (size_t i = 0; i < value.size(); i++)
            {
                if (const auto vertex = ReadVertex(value[i], IndexPath(path, i), map, errors))
                    ring.push_back(*vertex);
                else
                    isValid = false;
            }
            return isValid ? std::optional(std::move(ring)) : std::nullopt;
        }
    } // namespace

    std::optional<LayoutWater> ParseWater(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
    {
        ObjectReader reader(json, path, errors);
        LayoutWater water;
        const auto level = ReadHeight(reader, "level", true);
        const auto errorsBefore = errors.count();
        water.rects = ReadRectList(reader.get("rects"), reader.pathOf("rects"), map, errors);
        const auto* polygons = reader.get("polygons");
        if (polygons != nullptr && polygons->is_array() && polygons->size() > kMaxPolygonsPerBody)
            errors.add(reader.pathOf("polygons"), "a water body holds at most " + std::to_string(kMaxPolygonsPerBody) + " polygons");
        else
        {
            water.polygons = ReadList<std::vector<TileCoordsXY>>(
                polygons, reader.pathOf("polygons"), errors,
                [&](const json_t& item, const std::string& itemPath) { return ReadPolygon(item, itemPath, map, errors); });
        }
        water.shore = reader.boolean("shore").value_or(false);
        // Absent or empty lists are one error here; a shape that failed to read has reported its own.
        if (water.rects.empty() && water.polygons.empty() && errors.count() == errorsBefore)
            errors.add(path, "a water body needs at least one rectangle or polygon");
        reader.finish();
        if (!reader.isValid() || !level || (water.rects.empty() && water.polygons.empty()))
            return std::nullopt;
        water.level = *level;
        return water;
    }

    std::vector<TileCoordsXY> PolygonTiles(std::span<const TileCoordsXY> ring, int32_t width, int32_t height)
    {
        auto tiles = RasterisePolygon(ring, width, height);
        // The map border is never built on, as for rects.
        tiles.erase(
            std::remove_if(
                tiles.begin(), tiles.end(),
                [&](const TileCoordsXY& t) { return t.x < 1 || t.y < 1 || t.x > width - 2 || t.y > height - 2; }),
            tiles.end());
        return tiles;
    }

    std::vector<TileCoordsXY> WaterTiles(const LayoutWater& body, int32_t width, int32_t height)
    {
        auto tiles = PenTiles(body.rects);
        for (const auto& ring : body.polygons)
        {
            const auto covered = PolygonTiles(ring, width, height);
            tiles.insert(tiles.end(), covered.begin(), covered.end());
        }
        if (body.polygons.empty())
            return tiles;
        std::sort(tiles.begin(), tiles.end(), [](const TileCoordsXY& a, const TileCoordsXY& b) {
            return a.y != b.y ? a.y < b.y : a.x < b.x;
        });
        tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
        return tiles;
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
