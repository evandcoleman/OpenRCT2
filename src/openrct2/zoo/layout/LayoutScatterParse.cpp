/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "LayoutInternal.h"

#include <algorithm>
#include <limits>

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        constexpr int64_t kMaxScatterWeight = 65535;
        constexpr int64_t kMaxScatterMargin = 32;
        constexpr size_t kMaxScatterObjects = 64;

        std::optional<LayoutScatterObject> ParseScatterObject(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto id = reader.string("id", true);
            const auto weight = reader.integer("weight", 0, kMaxScatterWeight);
            reader.finish();
            if (!reader.isValid() || !id || (reader.has("weight") && !weight))
                return std::nullopt;
            return LayoutScatterObject{ *id, static_cast<uint32_t>(weight.value_or(1)) };
        }

        std::vector<LayoutScatterObject> ReadScatterObjects(ObjectReader& reader)
        {
            const auto path = reader.pathOf("objects");
            auto objects = ReadList<LayoutScatterObject>(
                reader.get("objects", true), path, reader.errors(),
                [&](const json_t& item, const std::string& itemPath) { return ParseScatterObject(item, itemPath, reader.errors()); });
            if (!reader.has("objects"))
                return objects;
            if (objects.empty())
                reader.errors().add(path, "a scatter needs at least one object");
            else if (objects.size() > kMaxScatterObjects)
                reader.errors().add(path, "a scatter takes at most " + std::to_string(kMaxScatterObjects) + " objects");
            else if (std::none_of(objects.begin(), objects.end(), [](const auto& object) { return object.weight > 0; }))
                reader.errors().add(path, "at least one object needs a weight above 0");
            return objects;
        }

        std::optional<double> ReadDensity(ObjectReader& reader)
        {
            const auto density = reader.number("density", 0.0, 1.0, true);
            if (density.has_value() && *density <= 0.0)
            {
                reader.errors().add(reader.pathOf("density"), "expected a number above 0, up to 1");
                return std::nullopt;
            }
            return density;
        }

        std::optional<LayoutScatterAvoid> ParseScatterAvoid(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            LayoutScatterAvoid avoid;
            avoid.paths = reader.boolean("paths").value_or(avoid.paths);
            avoid.pens = reader.boolean("pens").value_or(avoid.pens);
            avoid.houses = reader.boolean("houses").value_or(avoid.houses);
            avoid.footprints = reader.boolean("footprints").value_or(avoid.footprints);
            avoid.water = reader.boolean("water").value_or(avoid.water);
            avoid.shops = reader.boolean("shops").value_or(avoid.shops);
            const auto margin = reader.integer("margin", 0, kMaxScatterMargin);
            reader.finish();
            if (!reader.isValid() || (reader.has("margin") && !margin))
                return std::nullopt;
            avoid.margin = static_cast<int32_t>(margin.value_or(0));
            return avoid;
        }

        struct ScatterRegion
        {
            std::vector<TileRect> rects;
            std::optional<std::vector<TileCoordsXY>> polygon;

            bool isEmpty() const
            {
                return rects.empty() && !polygon.has_value();
            }
        };

        // `region` is `{ "rects": [...] }` or `{ "polygon": [[x, y], ...] }`, one or the other.
        ScatterRegion ReadScatterRegion(ObjectReader& reader, const MapBounds& map)
        {
            const auto* region = reader.get("region", true);
            if (region == nullptr)
                return {};
            ObjectReader regionReader(*region, reader.pathOf("region"), reader.errors());
            ScatterRegion result;
            if (regionReader.has("rects") == regionReader.has("polygon"))
            {
                if (regionReader.isValid())
                    reader.errors().add(regionReader.path(), "a scatter region needs exactly one of \"rects\" and \"polygon\"");
            }
            else if (regionReader.has("rects"))
            {
                result.rects = ReadRectList(regionReader.get("rects"), regionReader.pathOf("rects"), map, reader.errors());
                if (result.rects.empty() && regionReader.isValid())
                    reader.errors().add(regionReader.pathOf("rects"), "a scatter region needs at least one rectangle");
            }
            else
            {
                const auto polygonPath = regionReader.pathOf("polygon");
                result.polygon = ReadPolygon(*regionReader.get("polygon"), polygonPath, map, reader.errors());
                if (result.polygon && map.isKnown && PolygonTiles(*result.polygon, map.width, map.height).empty())
                    reader.errors().add(polygonPath, "the polygon covers no tile centre on the usable map");
            }
            regionReader.finish();
            return result;
        }

        // Objects, density and seed: what a scatter and a pen's scatter have in common.
        std::optional<LayoutScatterSpec> ReadScatterSpec(ObjectReader& reader)
        {
            LayoutScatterSpec spec;
            spec.objects = ReadScatterObjects(reader);
            const auto density = ReadDensity(reader);
            const auto seed = reader.integer("seed", 0, std::numeric_limits<uint32_t>::max(), true);
            if (spec.objects.empty() || !density || !seed)
                return std::nullopt;
            spec.density = *density;
            spec.seed = static_cast<uint32_t>(*seed);
            return spec;
        }
    } // namespace

    std::optional<LayoutScatter> ParseScatter(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
    {
        ObjectReader reader(json, path, errors);
        LayoutScatter scatter;
        auto region = ReadScatterRegion(reader, map);
        scatter.rects = std::move(region.rects);
        scatter.polygon = std::move(region.polygon);
        const auto spec = ReadScatterSpec(reader);
        std::optional<LayoutScatterAvoid> avoid = LayoutScatterAvoid{};
        if (const auto* avoidValue = reader.get("avoid"))
            avoid = ParseScatterAvoid(*avoidValue, reader.pathOf("avoid"), errors);
        reader.finish();
        if (!reader.isValid() || (scatter.rects.empty() && !scatter.polygon) || !spec || !avoid)
            return std::nullopt;
        scatter.spec = *spec;
        scatter.avoid = *avoid;
        return scatter;
    }

    std::optional<LayoutScatterSpec> ParsePenScatter(const json_t& json, const std::string& path, ErrorSink& errors)
    {
        ObjectReader reader(json, path, errors);
        const auto spec = ReadScatterSpec(reader);
        reader.finish();
        return reader.isValid() ? spec : std::nullopt;
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
