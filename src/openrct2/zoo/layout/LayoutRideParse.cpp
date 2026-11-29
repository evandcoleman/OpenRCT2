/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M30 (D-3784): reading a layout's `rides[]`.

#include "../../world/MapLimits.h"
#include "LayoutInternal.h"

#include <algorithm>
#include <array>
#include <utility>

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        using T = TrackElemType;

        // The pieces a layout track may use: what the monorail builds without a diagonal, a bank or a sloped curve (its
        // enabled groups are straight, station, slope and the flat curves).
        constexpr std::array<std::pair<std::string_view, TrackElemType>, 14> kPieces{ {
            { "flat", T::flat },
            { "beginStation", T::beginStation },
            { "middleStation", T::middleStation },
            { "endStation", T::endStation },
            { "flatToUp25", T::flatToUp25 },
            { "up25", T::up25 },
            { "up25ToFlat", T::up25ToFlat },
            { "flatToDown25", T::flatToDown25 },
            { "down25", T::down25 },
            { "down25ToFlat", T::down25ToFlat },
            { "leftQuarterTurn3Tiles", T::leftQuarterTurn3Tiles },
            { "rightQuarterTurn3Tiles", T::rightQuarterTurn3Tiles },
            { "leftQuarterTurn5Tiles", T::leftQuarterTurn5Tiles },
            { "rightQuarterTurn5Tiles", T::rightQuarterTurn5Tiles },
        } };

        std::string PieceNamesText()
        {
            std::string text;
            for (const auto& [name, type] : kPieces)
                text += (text.empty() ? "" : ", ") + std::string(name);
            return text;
        }

        std::optional<TrackElemType> ReadPiece(const json_t& value, const std::string& path, ErrorSink& errors)
        {
            if (value.is_string())
            {
                const auto text = value.get<std::string>();
                const auto it = std::find_if(kPieces.begin(), kPieces.end(), [&text](const auto& piece) { return piece.first == text; });
                if (it != kPieces.end())
                    return it->second;
            }
            errors.add(path, "expected one of: " + PieceNamesText());
            return std::nullopt;
        }

        std::optional<LayoutTrack> ParseTrack(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            const auto* startValue = reader.get("start", true);
            const auto start = startValue != nullptr ? ReadTile(*startValue, reader.pathOf("start"), map, errors) : std::nullopt;
            const auto z = reader.integer("z", kMinimumLandHeight, kMaximumLandHeight, true);
            const auto direction = reader.choice("direction", DirectionNames(), true);
            const auto* piecesValue = reader.get("pieces", true);
            const auto errorsBefore = errors.count();
            auto pieces = ReadList<TrackElemType>(piecesValue, reader.pathOf("pieces"), errors, [&errors](const json_t& item, const std::string& itemPath) {
                return ReadPiece(item, itemPath, errors);
            });
            if (piecesValue != nullptr && pieces.empty() && errors.count() == errorsBefore)
                errors.add(reader.pathOf("pieces"), "a track needs at least one piece");
            reader.finish();
            if (!reader.isValid() || !start || !z || !direction || pieces.empty())
                return std::nullopt;
            return LayoutTrack{ *start, static_cast<int32_t>(*z), static_cast<Direction>(*direction), std::move(pieces) };
        }
    } // namespace

    std::optional<LayoutRide> ParseRide(const json_t& json, const std::string& path, const MapBounds& map, ErrorSink& errors)
    {
        ObjectReader reader(json, path, errors);
        const auto object = reader.string("object", true);
        const auto name = reader.string("name");
        if (name.has_value())
            if (const auto problem = RideNameProblem(*name, "a ride name"); !problem.empty())
                errors.add(reader.pathOf("name"), problem);
        const auto* trackValue = reader.get("track", true);
        const auto track = trackValue != nullptr ? ParseTrack(*trackValue, reader.pathOf("track"), map, errors) : std::nullopt;
        const auto* entranceValue = reader.get("entrance", true);
        const auto entrance = entranceValue != nullptr ? ReadTile(*entranceValue, reader.pathOf("entrance"), map, errors)
                                                       : std::nullopt;
        const auto* exitValue = reader.get("exit", true);
        const auto exit = exitValue != nullptr ? ReadTile(*exitValue, reader.pathOf("exit"), map, errors) : std::nullopt;
        const auto price = ReadMoney(reader, "price", false);
        const auto isOpen = reader.boolean("open");
        reader.finish();
        if (!reader.isValid() || !object || !track || !entrance || !exit || (reader.has("price") && !price)
            || (reader.has("name") && !name))
            return std::nullopt;
        return LayoutRide{ *object, name, *track, *entrance, *exit, price.value_or(0), isOpen.value_or(true) };
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
