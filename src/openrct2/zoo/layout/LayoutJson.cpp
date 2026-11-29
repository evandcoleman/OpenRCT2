/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "LayoutJson.h"

#include "../../localisation/Formatting.h"
#include "../../world/MapLimits.h"

#include <algorithm>
#include <cmath>

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        constexpr double kMaxPounds = 1e9;
        constexpr double kMoneyResolution = 0.1; // money64 counts tenths of a pound

        std::string RangeText(int64_t low, int64_t high)
        {
            return "from " + std::to_string(low) + " to " + std::to_string(high);
        }

        // Where a coordinate falls against the map: usable (1..size-2), the border (0 or size-1), or outside it.
        enum class Placement : uint8_t
        {
            usable,
            border,
            outside,
        };

        Placement PlaceCoordinate(int64_t value, int32_t size)
        {
            if (value < 0 || value >= size)
                return Placement::outside;
            return value == 0 || value == size - 1 ? Placement::border : Placement::usable;
        }

        std::string BoundsText(const MapBounds& map)
        {
            return "tiles 1.." + std::to_string(map.width - 2) + " by 1.." + std::to_string(map.height - 2);
        }

        // The worst placement of the two ends of a tile range along both axes.
        std::optional<std::string> CheckRange(
            int64_t x0, int64_t y0, int64_t x1, int64_t y1, const MapBounds& map, std::string_view what)
        {
            if (!map.isKnown)
                return std::nullopt;
            const auto worst = std::max(
                { PlaceCoordinate(x0, map.width), PlaceCoordinate(x1, map.width), PlaceCoordinate(y0, map.height),
                  PlaceCoordinate(y1, map.height) });
            if (worst == Placement::outside)
                return std::string(what) + " is outside the map (usable " + BoundsText(map) + ")";
            if (worst == Placement::border)
                return std::string(what) + " is on the map border, which a layout may not use (usable " + BoundsText(map) + ")";
            return std::nullopt;
        }
    } // namespace

    std::string KeyPath(const std::string& path, std::string_view key)
    {
        return path + "." + std::string(key);
    }

    std::string IndexPath(const std::string& path, size_t index)
    {
        return path + "[" + std::to_string(index) + "]";
    }

    std::string TileName(const TileCoordsXY& tile)
    {
        return std::to_string(tile.x) + "," + std::to_string(tile.y);
    }

    const std::vector<std::string_view>& DirectionNames()
    {
        static const std::vector<std::string_view> names{ "west", "south", "east", "north" };
        return names;
    }

    ObjectReader::ObjectReader(const json_t& value, std::string path, ErrorSink& errors)
        : _value(&value)
        , _path(std::move(path))
        , _errors(errors)
        , _isObject(value.is_object())
    {
        if (!_isObject)
            _errors.add(_path, "expected an object");
    }

    const json_t* ObjectReader::get(std::string_view key, bool isRequired)
    {
        if (!_isObject)
            return nullptr;
        _read.insert(std::string(key));
        const auto it = _value->find(key);
        if (it == _value->end())
        {
            if (isRequired)
                _errors.add(pathOf(key), "required key is missing");
            return nullptr;
        }
        return &*it;
    }

    bool ObjectReader::has(std::string_view key) const
    {
        return _isObject && _value->contains(key);
    }

    std::optional<int64_t> ObjectReader::integer(std::string_view key, int64_t low, int64_t high, bool isRequired)
    {
        const auto* value = get(key, isRequired);
        return value == nullptr ? std::nullopt : ReadInteger(*value, pathOf(key), low, high, _errors);
    }

    std::optional<double> ObjectReader::number(std::string_view key, double low, double high, bool isRequired)
    {
        const auto* value = get(key, isRequired);
        if (value == nullptr)
            return std::nullopt;
        if (!value->is_number() || !std::isfinite(value->get<double>()) || value->get<double>() < low
            || value->get<double>() > high)
        {
            _errors.add(pathOf(key), "expected a number from " + std::to_string(low) + " to " + std::to_string(high));
            return std::nullopt;
        }
        return value->get<double>();
    }

    std::optional<int32_t> ReadHeight(ObjectReader& reader, std::string_view key, bool isRequired)
    {
        const auto value = reader.integer(key, kMinimumLandHeight, kMaximumLandHeight, isRequired);
        if (value.has_value() && (*value & 1) != 0)
        {
            reader.errors().add(reader.pathOf(key), "heights must be even");
            return std::nullopt;
        }
        return value.has_value() ? std::optional(static_cast<int32_t>(*value)) : std::nullopt;
    }

    std::optional<std::string> ObjectReader::string(std::string_view key, bool isRequired)
    {
        const auto* value = get(key, isRequired);
        return value == nullptr ? std::nullopt : ReadString(*value, pathOf(key), _errors);
    }

    std::optional<bool> ObjectReader::boolean(std::string_view key)
    {
        const auto* value = get(key);
        if (value == nullptr)
            return std::nullopt;
        if (!value->is_boolean())
        {
            _errors.add(pathOf(key), "expected true or false");
            return std::nullopt;
        }
        return value->get<bool>();
    }

    std::optional<size_t> ObjectReader::choice(
        std::string_view key, const std::vector<std::string_view>& names, bool isRequired)
    {
        const auto* value = get(key, isRequired);
        if (value == nullptr)
            return std::nullopt;
        if (value->is_string())
        {
            const auto text = value->get<std::string>();
            const auto it = std::find(names.begin(), names.end(), text);
            if (it != names.end())
                return static_cast<size_t>(it - names.begin());
        }
        std::string expected;
        for (const auto& name : names)
            expected += (expected.empty() ? "" : ", ") + std::string(name);
        _errors.add(pathOf(key), "expected one of: " + expected);
        return std::nullopt;
    }

    void ObjectReader::finish()
    {
        if (!_isObject)
            return;
        for (const auto& [key, ignored] : _value->items())
        {
            if (!_read.contains(key))
                _errors.add(pathOf(key), "unknown key");
        }
    }

    std::optional<int64_t> ReadInteger(
        const json_t& value, const std::string& path, int64_t low, int64_t high, ErrorSink& errors)
    {
        if (!value.is_number_integer() || value.get<int64_t>() < low || value.get<int64_t>() > high)
        {
            errors.add(path, "expected an integer " + RangeText(low, high));
            return std::nullopt;
        }
        return value.get<int64_t>();
    }

    std::optional<std::string> ReadString(const json_t& value, const std::string& path, ErrorSink& errors)
    {
        if (!value.is_string() || value.get<std::string>().empty())
        {
            errors.add(path, "expected a non-empty string");
            return std::nullopt;
        }
        return value.get<std::string>();
    }

    std::optional<TileCoordsXY> ReadTile(const json_t& value, const std::string& path, const MapBounds& map, ErrorSink& errors)
    {
        constexpr int64_t kCoordinateLimit = 1 << 20;
        if (!value.is_array() || value.size() != 2 || !value[0].is_number_integer() || !value[1].is_number_integer()
            || std::abs(value[0].get<int64_t>()) > kCoordinateLimit || std::abs(value[1].get<int64_t>()) > kCoordinateLimit)
        {
            errors.add(path, "expected a tile as [x, y]");
            return std::nullopt;
        }
        const auto x = value[0].get<int64_t>();
        const auto y = value[1].get<int64_t>();
        if (const auto problem = CheckRange(x, y, x, y, map, "tile " + std::to_string(x) + "," + std::to_string(y)))
        {
            errors.add(path, *problem);
            return std::nullopt;
        }
        return TileCoordsXY{ static_cast<int32_t>(x), static_cast<int32_t>(y) };
    }

    std::optional<TileRect> ReadRect(const json_t& value, const std::string& path, const MapBounds& map, ErrorSink& errors)
    {
        constexpr int64_t kCoordinateLimit = 1 << 20;
        const auto isCoordinate = [&value](size_t i) {
            return value[i].is_number_integer() && std::abs(value[i].get<int64_t>()) <= kCoordinateLimit;
        };
        if (!value.is_array() || value.size() != 4 || !isCoordinate(0) || !isCoordinate(1) || !isCoordinate(2)
            || !isCoordinate(3))
        {
            errors.add(path, "expected a rectangle as [x0, y0, x1, y1]");
            return std::nullopt;
        }
        const auto x0 = value[0].get<int64_t>();
        const auto y0 = value[1].get<int64_t>();
        const auto x1 = value[2].get<int64_t>();
        const auto y1 = value[3].get<int64_t>();
        if (x0 > x1 || y0 > y1)
        {
            errors.add(path, "rectangle corners must run from low to high (x0 <= x1, y0 <= y1)");
            return std::nullopt;
        }
        if (const auto problem = CheckRange(x0, y0, x1, y1, map, "rectangle"))
        {
            errors.add(path, *problem);
            return std::nullopt;
        }
        return TileRect{ static_cast<int32_t>(x0), static_cast<int32_t>(y0), static_cast<int32_t>(x1), static_cast<int32_t>(y1) };
    }

    std::vector<std::string> ReadStringList(const json_t* value, const std::string& path, ErrorSink& errors)
    {
        return ReadList<std::string>(value, path, errors, [&errors](const json_t& item, const std::string& itemPath) {
            return ReadString(item, itemPath, errors);
        });
    }

    std::vector<TileRect> ReadRectList(const json_t* value, const std::string& path, const MapBounds& map, ErrorSink& errors)
    {
        return ReadList<TileRect>(value, path, errors, [&](const json_t& item, const std::string& itemPath) {
            return ReadRect(item, itemPath, map, errors);
        });
    }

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

    static_assert(kMaxHouseNameCharacters == kUserStringMaxLength, "a ride name fits the ride rename window");

    std::string RideNameProblem(const std::string& name, std::string_view what)
    {
        const auto isSpace = [](unsigned char c) { return c == ' ' || (c >= '\t' && c <= '\r'); };
        if (std::all_of(name.begin(), name.end(), isSpace))
            return std::string(what) + " must not be empty or blank";
        if (std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c == 0x7F; }))
            return std::string(what) + " must not hold control characters";
        // Code points, not bytes: a UTF-8 continuation byte is 10xxxxxx.
        const auto characters = std::count_if(name.begin(), name.end(), [](unsigned char c) { return (c & 0xC0) != 0x80; });
        if (static_cast<size_t>(characters) > kMaxHouseNameCharacters)
            return std::string(what) + " is at most " + std::to_string(kMaxHouseNameCharacters) + " characters, not "
                + std::to_string(characters);
        return {};
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
