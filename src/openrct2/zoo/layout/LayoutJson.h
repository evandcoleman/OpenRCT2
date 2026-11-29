/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Json.hpp"
#include "ParkLayout.h"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// The strict JSON reading the layout parser is made of (M25, D-3700, D-3710): every reader takes the JSON path of the value
// it reads, records an error there for a wrong type or range, and gives back nothing, so the caller goes on and the
// document's other errors are found too.
namespace OpenRCT2::Zoo::Layout::Detail
{
    // Collects errors up to kMaxLayoutErrors; later ones are dropped.
    class ErrorSink
    {
    public:
        explicit ErrorSink(std::vector<LayoutError>& errors)
            : _errors(errors)
        {
        }

        void add(const std::string& path, std::string message)
        {
            if (_errors.size() < kMaxLayoutErrors)
                _errors.push_back({ path, std::move(message) });
        }

        size_t count() const
        {
            return _errors.size();
        }

    private:
        std::vector<LayoutError>& _errors;
    };

    std::string KeyPath(const std::string& path, std::string_view key);
    std::string IndexPath(const std::string& path, size_t index);
    std::string TileName(const TileCoordsXY& tile);

    // The map the tiles of a document are checked against. `isKnown` is false when the map itself failed to read, which
    // turns the range checks off (they would only add noise).
    struct MapBounds
    {
        int32_t width{};
        int32_t height{};
        bool isKnown{};
    };

    // One object: reads keys through it, and finish() reports every key nobody read.
    class ObjectReader
    {
    public:
        ObjectReader(const json_t& value, std::string path, ErrorSink& errors);

        bool isValid() const
        {
            return _isObject;
        }
        const std::string& path() const
        {
            return _path;
        }
        std::string pathOf(std::string_view key) const
        {
            return KeyPath(_path, key);
        }
        ErrorSink& errors()
        {
            return _errors;
        }

        // The value at `key` (marked as read), or nullptr when the key is absent. `isRequired` reports its absence.
        const json_t* get(std::string_view key, bool isRequired = false);
        bool has(std::string_view key) const;

        std::optional<int64_t> integer(std::string_view key, int64_t low, int64_t high, bool isRequired = false);
        std::optional<double> number(std::string_view key, double low, double high, bool isRequired = false);
        std::optional<std::string> string(std::string_view key, bool isRequired = false);
        std::optional<bool> boolean(std::string_view key);
        // One of `names`, by position.
        std::optional<size_t> choice(std::string_view key, const std::vector<std::string_view>& names, bool isRequired = false);

        void finish();

    private:
        const json_t* _value;
        std::string _path;
        ErrorSink& _errors;
        bool _isObject;
        std::set<std::string, std::less<>> _read;
    };

    // Money in the file is in pounds; money64 counts tenths of one, converted as the _GBP literal does.
    std::optional<money64> ReadMoney(ObjectReader& reader, std::string_view key, bool isRequired);

    // M28 (D-3763), M30: why `name` cannot name a ride (an exhibit house is one), or an empty string; `what` opens the
    // message ("a house name"). The rename action takes any text, so the layout keeps the names a player could type and
    // read: not blank, no control characters, within the rename window's limit.
    std::string RideNameProblem(const std::string& name, std::string_view what);

    // A land height: an integer in the engine's range that is even.
    std::optional<int32_t> ReadHeight(ObjectReader& reader, std::string_view key, bool isRequired);

    std::optional<int64_t> ReadInteger(
        const json_t& value, const std::string& path, int64_t low, int64_t high, ErrorSink& errors);
    std::optional<std::string> ReadString(const json_t& value, const std::string& path, ErrorSink& errors);
    std::optional<TileCoordsXY> ReadTile(const json_t& value, const std::string& path, const MapBounds& map, ErrorSink& errors);
    std::optional<TileRect> ReadRect(const json_t& value, const std::string& path, const MapBounds& map, ErrorSink& errors);
    // A list of `T`s read by `readOne` (which gets each element and its path); an element that fails to read is left out.
    // A value that is not a list is one error.
    template<typename T, typename Fn>
    std::vector<T> ReadList(const json_t* value, const std::string& path, ErrorSink& errors, Fn&& readOne)
    {
        std::vector<T> result;
        if (value == nullptr)
            return result;
        if (!value->is_array())
        {
            errors.add(path, "expected a list");
            return result;
        }
        for (size_t i = 0; i < value->size(); i++)
        {
            if (auto item = readOne((*value)[i], IndexPath(path, i)); item.has_value())
                result.push_back(std::move(*item));
        }
        return result;
    }

    std::vector<std::string> ReadStringList(const json_t* value, const std::string& path, ErrorSink& errors);
    std::vector<TileRect> ReadRectList(const json_t* value, const std::string& path, const MapBounds& map, ErrorSink& errors);

    // north/east/south/west as the builder's Direction: west 0, south 1, east 2, north 3.
    const std::vector<std::string_view>& DirectionNames();
} // namespace OpenRCT2::Zoo::Layout::Detail
