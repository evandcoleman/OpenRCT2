/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../../core/Imaging.h"
#include "../../core/Path.hpp"
#include "../../localisation/Formatting.h"
#include "../../management/Research.h"
#include "../../world/MapLimits.h"
#include "../../world/map_generator/PngTerrainGenerator.h"
#include "../enclosure/ExhibitKind.h"
#include "../harness/Scenarios.h"
#include "LayoutInternal.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <limits>

namespace OpenRCT2::Zoo::Layout
{
    using namespace Detail;

    namespace
    {
        constexpr int64_t kSchemaVersion = 1;
        constexpr int32_t kMinMapSize = 8;
        constexpr int64_t kMaxCount = 1024;
        constexpr int64_t kMaxStaff = 64;
        constexpr int64_t kMaxAnimalsPerEntry = 255;
        constexpr int64_t kMaxPoolDepth = 16;
        constexpr int64_t kMinMoatDepth = 2; // two land steps: what the enclosure detector's moat edge needs (D-3736)
        constexpr int64_t kMaxMoatDepth = 8;
        constexpr int64_t kMaxObjectiveYear = 25;
        constexpr size_t kMaxCreditsLength = 4096;
        constexpr double kMaxPounds = 1e9;
        constexpr double kMoneyResolution = 0.1; // money64 counts tenths of a pound

        static_assert(RESEARCH_FUNDING_NONE == 0 && RESEARCH_FUNDING_MAXIMUM == 3, "funding names are listed by value");

        const std::vector<std::string_view> kCategoryNames{ "beginner", "challenging", "expert", "real", "other" };
        const std::vector<std::string_view> kObjectiveKindNames{ "animalsBy", "speciesCount", "avgWelfareBy", "birthsBy" };
        const std::vector<std::string_view> kFundingNames{ "none", "minimum", "normal", "maximum" };
        const std::vector<std::string_view> kSexNames{ "female", "male" };
        const std::vector<std::string_view> kMoatKindNames{ "dry", "water" };

        // Money in the file is in pounds; money64 counts tenths of one, converted as the _GBP literal does.
        std::optional<money64> ReadMoney(ObjectReader& reader, std::string_view key, bool isRequired)
        {
            const auto pounds = reader.number(key, 0.0, kMaxPounds, isRequired);
            if (!pounds.has_value())
                return std::nullopt;
            const double tenths = *pounds / kMoneyResolution;
            constexpr double kRoundingSlack = 1e-6;
            if (std::abs(tenths - std::round(tenths)) > kRoundingSlack)
            {
                reader.errors().add(reader.pathOf(key), "money is counted in steps of 0.10");
                return std::nullopt;
            }
            return ToMoney64FromGBP(*pounds);
        }

        // M29 (D-3773): attribution text, kept as given.
        std::string ReadCredits(ObjectReader& root)
        {
            auto credits = root.string("credits").value_or(std::string{});
            if (credits.size() > kMaxCreditsLength)
            {
                root.errors().add(root.pathOf("credits"), "credits are longer than " + std::to_string(kMaxCreditsLength) + " characters");
                return {};
            }
            return credits;
        }

        Direction ToDirection(size_t index)
        {
            return static_cast<Direction>(index);
        }

        // ---- terrain, water, ownership ----
        std::optional<LayoutHeightmap> ParseHeightmap(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            LayoutHeightmap result;
            const auto png = reader.string("png", true);
            if (png.has_value())
            {
                const auto relative = std::filesystem::path(*png).lexically_normal();
                const bool isEscaping = relative.is_absolute() || relative.has_root_name()
                    || (!relative.empty() && *relative.begin() == "..") || relative == ".";
                if (isEscaping)
                    errors.add(reader.pathOf("png"), "the heightmap must be inside the layout file's directory");
                else
                    result.png = relative.generic_string();
            }
            if (const auto* origin = reader.get("origin"))
            {
                if (const auto tile = ReadTile(*origin, reader.pathOf("origin"), map, errors))
                    result.origin = *tile;
            }
            const auto low = reader.integer("low", kMinimumLandHeight, kMaximumLandHeight, true);
            const auto high = reader.integer("high", kMinimumLandHeight, kMaximumLandHeight, true);
            for (const auto& [key, value] : { std::pair{ "low", low }, std::pair{ "high", high } })
            {
                if (value.has_value() && (*value & 1) != 0)
                    errors.add(reader.pathOf(key), "heights must be even");
            }
            if (low.has_value() && high.has_value() && *low > *high)
                errors.add(path, "low must not be above high");
            result.low = static_cast<int32_t>(low.value_or(0));
            result.high = static_cast<int32_t>(high.value_or(0));
            reader.finish();
            return reader.isValid() && png.has_value() && !result.png.empty() && low && high ? std::optional(result) : std::nullopt;
        }

        std::optional<LayoutRegion> ParseRegion(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            LayoutRegion region;
            const auto* rect = reader.get("rect", true);
            const auto rectValue = rect != nullptr ? ReadRect(*rect, reader.pathOf("rect"), map, errors) : std::nullopt;
            const bool hasHeight = reader.has("height");
            const bool hasRaise = reader.has("raise");
            std::optional<int32_t> value;
            if (hasHeight == hasRaise)
                errors.add(path, "a region needs exactly one of \"height\" and \"raise\"");
            else if (hasHeight)
                value = ReadHeight(reader, "height", true);
            else if (const auto raise = reader.integer("raise", -kMaximumLandHeight, kMaximumLandHeight, true))
            {
                if ((*raise & 1) != 0)
                    errors.add(reader.pathOf("raise"), "a raise must be even");
                else
                    value = static_cast<int32_t>(*raise);
                region.isRelative = true;
            }
            reader.finish();
            if (!reader.isValid() || !rectValue || !value)
                return std::nullopt;
            region.rect = *rectValue;
            region.value = *value;
            return region;
        }

        void ParseTerrain(const json_t& json, ParkLayout& layout, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, "$.terrain", errors);
            if (const auto base = ReadHeight(reader, "baseHeight", false))
                layout.terrain.baseHeight = *base;
            if (const auto* heightmap = reader.get("heightmap"))
                layout.terrain.heightmap = ParseHeightmap(*heightmap, reader.pathOf("heightmap"), map, errors);
            layout.terrain.regions = ReadList<LayoutRegion>(
                reader.get("regions"), reader.pathOf("regions"), errors,
                [&](const json_t& item, const std::string& path) { return ParseRegion(item, path, map, errors); });
            reader.finish();
        }

        void ParseOwnership(const json_t& json, ParkLayout& layout, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, "$.ownership", errors);
            layout.ownAll = reader.boolean("ownAll").value_or(true);
            layout.unown = ReadRectList(reader.get("unown"), reader.pathOf("unown"), map, errors);
            reader.finish();
        }

        // ---- entrance, paths, spawns ----
        std::optional<LayoutEntrance> ParseEntrance(const json_t& json, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, "$.entrance", errors);
            const auto* tileValue = reader.get("tile", true);
            const auto tile = tileValue != nullptr ? ReadTile(*tileValue, reader.pathOf("tile"), map, errors) : std::nullopt;
            const auto facing = reader.choice("facing", DirectionNames(), true);
            reader.finish();
            if (!reader.isValid() || !tile || !facing)
                return std::nullopt;
            return LayoutEntrance{ *tile, ToDirection(*facing) };
        }

        // The highest deck FootpathPlaceAction takes (1984 coords, 8 per land-height unit).
        constexpr int32_t kMaxBridgeHeight = 248;

        std::optional<LayoutBridge> ParseBridge(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto height = ReadHeight(reader, "height", true);
            if (height && *height > kMaxBridgeHeight)
                errors.add(reader.pathOf("height"), "a bridge deck can be at most " + std::to_string(kMaxBridgeHeight) + " high");
            reader.finish();
            if (!reader.isValid() || !height || *height > kMaxBridgeHeight)
                return std::nullopt;
            return LayoutBridge{ *height };
        }

        std::optional<LayoutPath> ParsePath(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto* fromValue = reader.get("from", true);
            const auto* toValue = reader.get("to", true);
            const auto from = fromValue != nullptr ? ReadTile(*fromValue, reader.pathOf("from"), map, errors) : std::nullopt;
            const auto to = toValue != nullptr ? ReadTile(*toValue, reader.pathOf("to"), map, errors) : std::nullopt;
            const auto isQueue = reader.boolean("queue");
            const auto* bridgeValue = reader.get("bridge");
            const auto bridge = bridgeValue != nullptr ? ParseBridge(*bridgeValue, reader.pathOf("bridge"), errors) : std::nullopt;
            reader.finish();
            if (!reader.isValid() || !from || !to || (bridgeValue != nullptr && !bridge))
                return std::nullopt;
            if (bridge && isQueue.value_or(false))
            {
                errors.add(reader.pathOf("queue"), "a bridge cannot be a queue");
                return std::nullopt;
            }
            if (from->x != to->x && from->y != to->y)
            {
                errors.add(path, "a path must be a straight line (the same x or the same y at both ends)");
                return std::nullopt;
            }
            return LayoutPath{ *from, *to, isQueue.value_or(false), bridge };
        }

        std::optional<LayoutSpawn> ParseSpawn(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto* tileValue = reader.get("tile", true);
            const auto tile = tileValue != nullptr ? ReadTile(*tileValue, reader.pathOf("tile"), map, errors) : std::nullopt;
            const auto facing = reader.choice("facing", DirectionNames(), true);
            reader.finish();
            if (!reader.isValid() || !tile || !facing)
                return std::nullopt;
            return LayoutSpawn{ *tile, ToDirection(*facing) };
        }

        // ---- scenario ----
        std::optional<ZooObjectiveSpec> ParseObjective(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto kind = reader.choice("kind", kObjectiveKindNames, true);
            const auto year = reader.integer("year", 1, kMaxObjectiveYear, true);
            const auto target = reader.integer("target", 1, 500, true);
            const auto welfare = reader.integer("welfare", 0, 255);
            const auto housed = reader.integer("housed", 0, 255);
            std::optional<ExhibitKind> requiredKind;
            if (const auto* name = reader.get("requiredKind"))
            {
                requiredKind = name->is_string() ? ExhibitKindFromName(name->get<std::string>()) : std::nullopt;
                if (!requiredKind.has_value() || *requiredKind == ExhibitKind::count)
                    errors.add(reader.pathOf("requiredKind"), "expected one of: pen, water, aviary, tank");
            }
            reader.finish();
            if (!reader.isValid() || !kind || !year || !target)
                return std::nullopt;

            ZooObjectiveSpec spec;
            spec.kind = static_cast<ZooObjectiveKind>(*kind + 1);
            spec.year = static_cast<uint8_t>(*year);
            spec.target = static_cast<uint16_t>(*target);
            const bool isWelfare = spec.kind == ZooObjectiveKind::avgWelfareBy;
            const bool isBirths = spec.kind == ZooObjectiveKind::birthsBy;
            if (welfare.has_value() && !isWelfare)
                errors.add(reader.pathOf("welfare"), "\"welfare\" belongs to avgWelfareBy objectives");
            if (housed.has_value() && !isBirths)
                errors.add(reader.pathOf("housed"), "\"housed\" belongs to birthsBy objectives");
            if (requiredKind.has_value() && spec.kind != ZooObjectiveKind::speciesCount && !isBirths)
                errors.add(reader.pathOf("requiredKind"), "\"requiredKind\" belongs to speciesCount and birthsBy objectives");
            if (spec.kind == ZooObjectiveKind::speciesCount && *target > 32)
                errors.add(reader.pathOf("target"), "a species objective takes 1 to 32 species");
            spec.welfare = static_cast<uint8_t>(isWelfare ? welfare.value_or(0) : housed.value_or(0));
            spec.requiredKind = requiredKind;
            return spec;
        }

        std::optional<LayoutScenario> ParseScenario(const json_t& json, ErrorSink& errors)
        {
            ObjectReader reader(json, "$.scenario", errors);
            LayoutScenario scenario;
            const auto name = reader.string("name", true);
            scenario.details = reader.get("details") != nullptr && json["details"].is_string() ? json["details"].get<std::string>() : "";
            if (reader.has("details") && !json["details"].is_string())
                errors.add(reader.pathOf("details"), "expected a string");
            if (const auto category = reader.choice("category", kCategoryNames))
                scenario.category = static_cast<Scenario::Category>(*category);
            if (const auto* objective = reader.get("objective"))
            {
                if (const auto spec = ParseObjective(*objective, reader.pathOf("objective"), errors))
                    scenario.objective = *spec;
            }
            reader.finish();
            if (!reader.isValid() || !name)
                return std::nullopt;
            scenario.name = *name;
            return scenario;
        }

        // ---- pens ----
        std::optional<LayoutGate> ParseGate(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto* tileValue = reader.get("tile", true);
            const auto tile = tileValue != nullptr ? ReadTile(*tileValue, reader.pathOf("tile"), map, errors) : std::nullopt;
            const auto edge = reader.choice("edge", DirectionNames(), true);
            const auto object = reader.string("object");
            reader.finish();
            if (!reader.isValid() || !tile || !edge)
                return std::nullopt;
            return LayoutGate{ *tile, ToDirection(*edge), object.value_or(std::string(kGateObject)) };
        }

        std::optional<LayoutDoor> ParseDoor(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto object = reader.string("object");
            reader.finish();
            if (!reader.isValid())
                return std::nullopt;
            return LayoutDoor{ object.value_or(std::string(kLayoutNetDoorObject)) };
        }

        LayoutHabitat ParseHabitat(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            LayoutHabitat habitat;
            habitat.troughs = static_cast<uint32_t>(reader.integer("troughs", 0, kMaxCount).value_or(0));
            habitat.enrichment = static_cast<uint32_t>(reader.integer("enrichment", 0, kMaxCount).value_or(0));
            habitat.foliage = static_cast<uint32_t>(reader.integer("foliage", 0, kMaxCount).value_or(0));
            habitat.ponds = static_cast<uint32_t>(reader.integer("ponds", 0, kMaxCount).value_or(0));
            reader.finish();
            return habitat;
        }

        std::optional<LayoutPool> ParsePool(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            auto rects = ReadRectList(reader.get("rects", true), reader.pathOf("rects"), map, errors);
            if (reader.has("rects") && rects.empty())
                errors.add(reader.pathOf("rects"), "a pool needs at least one rectangle");
            const auto depth = reader.integer("depth", 1, kMaxPoolDepth, true);
            const auto glass = reader.choice("glass", DirectionNames());
            reader.finish();
            if (!reader.isValid() || rects.empty() || !depth)
                return std::nullopt;
            LayoutPool pool;
            pool.rects = std::move(rects);
            pool.depth = static_cast<uint8_t>(*depth);
            if (glass.has_value())
                pool.glass = ToDirection(*glass);
            return pool;
        }

        std::optional<LayoutAnimals> ParseAnimals(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto species = reader.string("species", true);
            const auto count = reader.integer("count", 1, kMaxAnimalsPerEntry, true);
            const auto sex = reader.choice("sex", kSexNames);
            reader.finish();
            if (!reader.isValid() || !species || !count)
                return std::nullopt;
            LayoutAnimals animals;
            animals.species = *species;
            animals.count = static_cast<uint32_t>(*count);
            if (sex.has_value())
                animals.sex = static_cast<AnimalSex>(*sex);
            return animals;
        }

        std::optional<LayoutPen> ParsePen(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            LayoutPen pen;
            pen.rects = ReadRectList(reader.get("rects", true), reader.pathOf("rects"), map, errors);
            if (reader.has("rects") && pen.rects.empty())
                errors.add(reader.pathOf("rects"), "a pen needs at least one rectangle");
            const auto barrier = reader.string("barrier", true);
            if (const auto* gate = reader.get("gate"))
                pen.gate = ParseGate(*gate, reader.pathOf("gate"), map, errors);
            if (const auto* door = reader.get("door"))
                pen.door = ParseDoor(*door, reader.pathOf("door"), errors);
            pen.surface = reader.string("surface").value_or("");
            if (const auto* habitat = reader.get("habitat"))
                pen.habitat = ParseHabitat(*habitat, reader.pathOf("habitat"), errors);
            if (const auto* pool = reader.get("pool"))
                pen.pool = ParsePool(*pool, reader.pathOf("pool"), map, errors);
            pen.animals = ReadList<LayoutAnimals>(
                reader.get("animals"), reader.pathOf("animals"), errors,
                [&](const json_t& item, const std::string& itemPath) { return ParseAnimals(item, itemPath, errors); });
            if (const auto* scatter = reader.get("scatter"))
                pen.scatter = ParsePenScatter(*scatter, reader.pathOf("scatter"), errors);
            reader.finish();
            if (!reader.isValid() || pen.rects.empty() || !barrier || (reader.has("gate") && !pen.gate)
                || (reader.has("door") && !pen.door) || (reader.has("pool") && !pen.pool)
                || (reader.has("scatter") && !pen.scatter))
                return std::nullopt;
            pen.barrier = *barrier;
            return pen;
        }

        // ---- M26: houses and moats ----
        std::optional<LayoutDisplaySpecies> ParseDisplaySpecies(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto id = reader.string("id", true);
            const auto count = reader.integer("count", 1, kMaxAnimalsPerEntry, true);
            reader.finish();
            if (!reader.isValid() || !id || !count)
                return std::nullopt;
            return LayoutDisplaySpecies{ *id, static_cast<uint32_t>(*count) };
        }

        std::optional<LayoutDisplay> ParseDisplay(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto name = reader.string("kind", true);
            std::optional<DisplayKind> kind;
            if (name.has_value())
            {
                kind = DisplayKindFromName(*name);
                if (!kind.has_value())
                    errors.add(reader.pathOf("kind"), "unknown display kind \"" + *name + "\"");
            }
            LayoutDisplay display;
            display.species = ReadList<LayoutDisplaySpecies>(
                reader.get("species"), reader.pathOf("species"), errors,
                [&](const json_t& item, const std::string& itemPath) { return ParseDisplaySpecies(item, itemPath, errors); });
            reader.finish();
            if (!reader.isValid() || !kind)
                return std::nullopt;
            display.kind = *kind;
            return display;
        }

        static_assert(kMaxHouseNameCharacters == kUserStringMaxLength, "a house name fits the ride rename window");

        // M28 (D-3763): why `name` cannot name a ride, or an empty string. The rename action takes any text, so the
        // layout keeps the names a player could type and read: not blank, no control characters, within the window's limit.
        std::string HouseNameProblem(const std::string& name)
        {
            const auto isSpace = [](unsigned char c) { return c == ' ' || (c >= '\t' && c <= '\r'); };
            if (std::all_of(name.begin(), name.end(), isSpace))
                return "a house name must not be empty or blank";
            if (std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c == 0x7F; }))
                return "a house name must not hold control characters";
            // Code points, not bytes: a UTF-8 continuation byte is 10xxxxxx.
            const auto characters = std::count_if(name.begin(), name.end(), [](unsigned char c) { return (c & 0xC0) != 0x80; });
            if (static_cast<size_t>(characters) > kMaxHouseNameCharacters)
                return "a house name is at most " + std::to_string(kMaxHouseNameCharacters) + " characters, not "
                    + std::to_string(characters);
            return {};
        }

        std::optional<LayoutHouse> ParseHouse(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto object = reader.string("object", true);
            const auto* tileValue = reader.get("tile", true);
            const auto tile = tileValue != nullptr ? ReadTile(*tileValue, reader.pathOf("tile"), map, errors) : std::nullopt;
            const auto facing = reader.choice("facing", DirectionNames(), true);
            const auto name = reader.string("name", false);
            if (name.has_value())
                if (const auto problem = HouseNameProblem(*name); !problem.empty())
                    errors.add(reader.pathOf("name"), problem);
            LayoutHouse house;
            house.displays = ReadList<LayoutDisplay>(
                reader.get("displays"), reader.pathOf("displays"), errors,
                [&](const json_t& item, const std::string& itemPath) { return ParseDisplay(item, itemPath, errors); });
            if (house.displays.size() > kMaxHouseDisplays)
                errors.add(
                    reader.pathOf("displays"), "a house holds at most " + std::to_string(kMaxHouseDisplays) + " displays");
            reader.finish();
            if (!reader.isValid() || !object || !tile || !facing)
                return std::nullopt;
            house.object = *object;
            house.tile = *tile;
            house.facing = ToDirection(*facing);
            house.name = name;
            return house;
        }

        std::optional<LayoutMoat> ParseMoat(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto kind = reader.choice("kind", kMoatKindNames, true);
            auto rects = ReadRectList(reader.get("rects", true), reader.pathOf("rects"), map, errors);
            if (reader.has("rects") && rects.empty())
                errors.add(reader.pathOf("rects"), "a moat needs at least one rectangle");
            const auto depth = reader.integer("depth", kMinMoatDepth, kMaxMoatDepth);
            const bool isWater = kind.has_value() && *kind == 1;
            std::optional<int32_t> level;
            if (isWater)
                level = ReadHeight(reader, "level", true);
            else if (reader.has("level"))
            {
                reader.get("level");
                errors.add(reader.pathOf("level"), "\"level\" belongs to water moats");
            }
            reader.finish();
            // The trench floor is `depth` steps below the water; the map has no land lower than kMinimumLandHeight.
            const int32_t steps = depth.has_value() ? static_cast<int32_t>(*depth) : static_cast<int32_t>(kDefaultMoatDepth);
            if (isWater && level && *level - steps * kMoatStepUnits < static_cast<int32_t>(kMinimumLandHeight))
                errors.add(
                    reader.pathOf("level"),
                    "a water moat of depth " + std::to_string(steps) + " at level " + std::to_string(*level)
                        + " would be cut below the lowest land height (" + std::to_string(kMinimumLandHeight)
                        + "); raise the level or make the moat shallower");
            if (!reader.isValid() || !kind || rects.empty() || (isWater && !level))
                return std::nullopt;
            LayoutMoat moat;
            moat.kind = isWater ? MoatKind::water : MoatKind::dry;
            moat.rects = std::move(rects);
            moat.depth = static_cast<uint8_t>(depth.value_or(kDefaultMoatDepth));
            moat.level = level.value_or(0);
            return moat;
        }

        // ---- scenery, additions, shops ----
        std::optional<LayoutScenery> ParseScenery(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto* tileValue = reader.get("tile", true);
            const auto tile = tileValue != nullptr ? ReadTile(*tileValue, reader.pathOf("tile"), map, errors) : std::nullopt;
            const auto object = reader.string("object", true);
            const auto facing = reader.choice("facing", DirectionNames());
            reader.finish();
            if (!reader.isValid() || !tile || !object)
                return std::nullopt;
            return LayoutScenery{ *tile, *object, ToDirection(facing.value_or(0)) };
        }

        std::optional<LayoutPathAddition> ParsePathAddition(
            const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto* tileValue = reader.get("tile", true);
            const auto tile = tileValue != nullptr ? ReadTile(*tileValue, reader.pathOf("tile"), map, errors) : std::nullopt;
            const auto object = reader.string("object", true);
            reader.finish();
            if (!reader.isValid() || !tile || !object)
                return std::nullopt;
            return LayoutPathAddition{ *tile, *object };
        }

        std::optional<LayoutShop> ParseShop(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto object = reader.string("object", true);
            const auto* tileValue = reader.get("tile", true);
            const auto tile = tileValue != nullptr ? ReadTile(*tileValue, reader.pathOf("tile"), map, errors) : std::nullopt;
            const auto facing = reader.choice("facing", DirectionNames(), true);
            reader.finish();
            if (!reader.isValid() || !tile || !object || !facing)
                return std::nullopt;
            return LayoutShop{ *object, *tile, ToDirection(*facing) };
        }

        // ---- staff, research, finances ----
        void ParseStaff(const json_t& json, ParkLayout& layout, ErrorSink& errors)
        {
            ObjectReader reader(json, "$.staff", errors);
            layout.staff.zookeepers = static_cast<uint32_t>(reader.integer("zookeepers", 0, kMaxStaff).value_or(0));
            layout.staff.vets = static_cast<uint32_t>(reader.integer("vets", 0, kMaxStaff).value_or(0));
            reader.finish();
        }

        std::optional<LayoutResearchStep> ParseResearchStep(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const bool hasAnimals = reader.has("animals");
            const bool hasRides = reader.has("rides");
            if (hasAnimals == hasRides)
            {
                errors.add(path, "a research step needs exactly one of \"animals\" and \"rides\"");
                reader.get("animals");
                reader.get("rides");
                reader.finish();
                return std::nullopt;
            }
            const std::string_view key = hasAnimals ? "animals" : "rides";
            ObjectReader lists(*reader.get(key), reader.pathOf(key), errors);
            LayoutResearchStep step;
            step.isAnimals = hasAnimals;
            step.invented = ReadStringList(lists.get("invented"), lists.pathOf("invented"), errors);
            step.uninvented = ReadStringList(lists.get("uninvented"), lists.pathOf("uninvented"), errors);
            lists.finish();
            reader.finish();
            if (!reader.isValid() || !lists.isValid())
                return std::nullopt;
            return step;
        }

        void ParseResearch(const json_t& json, ParkLayout& layout, ErrorSink& errors)
        {
            ObjectReader reader(json, "$.research", errors);
            if (const auto funding = reader.choice("funding", kFundingNames))
                layout.research.funding = static_cast<uint8_t>(*funding);
            layout.research.uninventedSceneryGroups = ReadStringList(
                reader.get("uninventedSceneryGroups"), reader.pathOf("uninventedSceneryGroups"), errors);
            layout.research.steps = ReadList<LayoutResearchStep>(
                reader.get("steps"), reader.pathOf("steps"), errors,
                [&](const json_t& item, const std::string& path) { return ParseResearchStep(item, path, errors); });
            reader.finish();
        }

        std::optional<LayoutFinances> ParseFinances(const json_t& json, ErrorSink& errors)
        {
            ObjectReader reader(json, "$.finances", errors);
            const auto cash = ReadMoney(reader, "cash", true);
            const auto loan = ReadMoney(reader, "loan", true);
            const auto maxLoan = ReadMoney(reader, "maxLoan", true);
            reader.finish();
            if (!reader.isValid() || !cash || !loan || !maxLoan)
                return std::nullopt;
            if (*loan > *maxLoan)
                errors.add("$.finances.loan", "the loan is above the loan limit");
            return LayoutFinances{ *cash, *loan, *maxLoan };
        }

        // ---- the document ----
        std::optional<MapBounds> ParseMap(const json_t& json, ErrorSink& errors)
        {
            ObjectReader reader(json, "$.map", errors);
            const auto width = reader.integer("width", kMinMapSize, kMaximumMapSizeTechnical, true);
            const auto height = reader.integer("height", kMinMapSize, kMaximumMapSizeTechnical, true);
            reader.finish();
            if (!reader.isValid() || !width || !height)
                return std::nullopt;
            return MapBounds{ static_cast<int32_t>(*width), static_cast<int32_t>(*height), true };
        }

        void ParseSeed(const json_t& json, ParkLayout& layout, ErrorSink& errors)
        {
            constexpr int64_t kMaxSeed = std::numeric_limits<uint32_t>::max();
            if (!json.is_array() || json.size() != 2)
            {
                errors.add("$.seed", "expected two integers as [seed0, seed1]");
                return;
            }
            const auto first = ReadInteger(json[0], "$.seed[0]", 0, kMaxSeed, errors);
            const auto second = ReadInteger(json[1], "$.seed[1]", 0, kMaxSeed, errors);
            if (first && second)
                layout.seed = { static_cast<uint32_t>(*first), static_cast<uint32_t>(*second) };
        }

        template<typename T, typename Fn>
        std::vector<T> ReadSection(ObjectReader& root, std::string_view key, ErrorSink& errors, Fn&& readOne)
        {
            return ReadList<T>(root.get(key), root.pathOf(key), errors, readOne);
        }

        // Reads every field; false when a field failed.
        void ReadDocument(const json_t& document, ParkLayout& layout, ErrorSink& errors)
        {
            ObjectReader root(document, "$", errors);
            if (!root.isValid())
                return;
            if (const auto version = root.integer("schemaVersion", kSchemaVersion, kSchemaVersion, true); !version.has_value()
                && root.has("schemaVersion"))
                errors.add("$.schemaVersion", "unsupported schema version (this build reads version 1)");
            if (const auto* seed = root.get("seed"))
                ParseSeed(*seed, layout, errors);

            MapBounds map;
            if (const auto* mapValue = root.get("map", true))
            {
                if (const auto bounds = ParseMap(*mapValue, errors))
                {
                    map = *bounds;
                    layout.width = map.width;
                    layout.height = map.height;
                }
            }

            if (const auto* terrain = root.get("terrain"))
                ParseTerrain(*terrain, layout, map, errors);
            layout.water = ReadSection<LayoutWater>(root, "water", errors, [&](const json_t& item, const std::string& path) {
                return ParseWater(item, path, map, errors);
            });
            if (const auto* ownership = root.get("ownership"))
                ParseOwnership(*ownership, layout, map, errors);
            if (const auto* entrance = root.get("entrance"))
                layout.entrance = ParseEntrance(*entrance, map, errors);
            layout.paths = ReadSection<LayoutPath>(root, "paths", errors, [&](const json_t& item, const std::string& path) {
                return ParsePath(item, path, map, errors);
            });
            layout.peepSpawns = ReadSection<LayoutSpawn>(
                root, "peepSpawns", errors,
                [&](const json_t& item, const std::string& path) { return ParseSpawn(item, path, map, errors); });
            if (const auto* scenario = root.get("scenario"))
                layout.scenario = ParseScenario(*scenario, errors);
            layout.unloadSpecies = ReadStringList(root.get("unloadSpecies"), root.pathOf("unloadSpecies"), errors);
            layout.objects = ReadStringList(root.get("objects"), root.pathOf("objects"), errors);
            layout.sceneryGroups = ReadStringList(root.get("sceneryGroups"), root.pathOf("sceneryGroups"), errors);
            layout.pens = ReadSection<LayoutPen>(root, "pens", errors, [&](const json_t& item, const std::string& path) {
                return ParsePen(item, path, map, errors);
            });
            layout.moats = ReadSection<LayoutMoat>(root, "moats", errors, [&](const json_t& item, const std::string& path) {
                return ParseMoat(item, path, map, errors);
            });
            layout.houses = ReadSection<LayoutHouse>(root, "houses", errors, [&](const json_t& item, const std::string& path) {
                return ParseHouse(item, path, map, errors);
            });
            layout.scenery = ReadSection<LayoutScenery>(root, "scenery", errors, [&](const json_t& item, const std::string& path) {
                return ParseScenery(item, path, map, errors);
            });
            layout.scatter = ReadSection<LayoutScatter>(root, "scatter", errors, [&](const json_t& item, const std::string& path) {
                return ParseScatter(item, path, map, errors);
            });
            layout.footprints = ReadSection<LayoutFootprint>(root, "footprints", errors, [&](const json_t& item, const std::string& path) {
                return ParseFootprint(item, path, map, errors);
            });
            layout.pathAdditions = ReadSection<LayoutPathAddition>(
                root, "pathAdditions", errors,
                [&](const json_t& item, const std::string& path) { return ParsePathAddition(item, path, map, errors); });
            layout.shops = ReadSection<LayoutShop>(root, "shops", errors, [&](const json_t& item, const std::string& path) {
                return ParseShop(item, path, map, errors);
            });
            if (const auto* staff = root.get("staff"))
                ParseStaff(*staff, layout, errors);
            if (const auto* research = root.get("research"))
                ParseResearch(*research, layout, errors);
            if (const auto* finances = root.get("finances"))
                layout.finances = ParseFinances(*finances, errors);
            layout.entranceFee = ReadMoney(root, "entranceFee", false);
            layout.isOpen = root.boolean("open").value_or(true);
            layout.credits = ReadCredits(root);
            root.finish();
        }

        // The directory a layout's files are relative to: an empty one (`zoo buildpark park.json`) is the working directory.
        std::string DirectoryOrHere(const std::string& layoutDir)
        {
            return layoutDir.empty() ? "." : layoutDir;
        }

        // Whether `path` resolves, symlinks and all, to a place inside `directory`. Both are made absolute first:
        // weakly_canonical of a relative or empty path is not reliable across standard libraries.
        bool IsInside(const std::filesystem::path& path, const std::filesystem::path& directory)
        {
            const auto resolve = [](const std::filesystem::path& p) { return std::filesystem::weakly_canonical(std::filesystem::absolute(p)); };
            const auto relative = resolve(path).lexically_relative(resolve(directory));
            return !relative.empty() && *relative.begin() != "..";
        }
    } // namespace

    HeightmapReader PngHeightmapReader(const std::string& layoutDir)
    {
        return [layoutDir = DirectoryOrHere(layoutDir)](const std::string& absolutePath) {
            if (!IsInside(absolutePath, layoutDir))
                throw std::runtime_error("the heightmap resolves to a place outside the layout file's directory");
            auto image = Imaging::ReadFromFile(absolutePath, ImageFormat::png32);
            return World::MapGenerator::HeightMapFromImage(image, kMaximumMapSizePractical);
        };
    }

    ParsedLayout ParseLayout(const json_t& document, const std::string& layoutDir, const HeightmapReader& readHeightmap)
    {
        ParsedLayout parsed;
        ErrorSink errors(parsed.errors);
        ReadDocument(document, parsed.layout, errors);
        if (!parsed.errors.empty())
            return parsed;
        ResolveLayoutTerrain(parsed.layout, readHeightmap, DirectoryOrHere(layoutDir), errors);
        if (!parsed.errors.empty())
            return parsed;
        ValidateLayoutGeometry(parsed.layout, errors);
        return parsed;
    }

    ParsedLayout ParseLayout(const json_t& document, const std::string& layoutDir)
    {
        return ParseLayout(document, layoutDir, PngHeightmapReader(layoutDir));
    }

    ParsedLayout ParseLayoutFile(const std::string& layoutPath)
    {
        json_t document;
        try
        {
            document = Json::ReadFromFile(layoutPath);
        }
        catch (const std::exception& e)
        {
            ParsedLayout parsed;
            parsed.errors.push_back({ "$", std::string("cannot read the layout: ") + e.what() });
            return parsed;
        }
        return ParseLayout(document, Path::GetDirectory(layoutPath));
    }

    std::string FormatLayoutError(const std::string& file, const LayoutError& error)
    {
        return file + ": " + error.path + ": " + error.message;
    }
} // namespace OpenRCT2::Zoo::Layout
