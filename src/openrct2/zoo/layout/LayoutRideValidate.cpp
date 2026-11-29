/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M30 (D-3784): where a layout's rides stand, checked against the layout before anything is built.

#include "LayoutInternal.h"

#include <algorithm>
#include <cstdlib>
#include <map>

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

        bool IsStation(TrackElemType piece)
        {
            return piece == TrackElemType::beginStation || piece == TrackElemType::middleStation
                || piece == TrackElemType::endStation;
        }

        // What a ride may not stand on, by tile: the JSON path of the element that holds it.
        std::map<int64_t, std::string> Occupants(const ParkLayout& layout)
        {
            std::map<int64_t, std::string> occupant;
            const auto add = [&](const std::string& path, const std::vector<TileCoordsXY>& tiles) {
                for (const auto& tile : tiles)
                    occupant.emplace(Key(tile), path);
            };
            for (size_t i = 0; i < layout.houses.size(); i++)
            {
                const auto doors = DoorsOf(layout.houses[i]);
                auto tiles = HouseFootprint(layout.houses[i]);
                tiles.push_back(doors.entrance);
                tiles.push_back(doors.exit);
                add(IndexPath("$.houses", i), tiles);
            }
            for (size_t i = 0; i < layout.shops.size(); i++)
                add(IndexPath("$.shops", i), { layout.shops[i].tile });
            for (size_t i = 0; i < layout.footprints.size(); i++)
                add(IndexPath("$.footprints", i), PenTiles({ layout.footprints[i].rect }));
            for (size_t i = 0; i < layout.scenery.size(); i++)
                add(IndexPath("$.scenery", i), { layout.scenery[i].tile });
            for (const auto& entrance : layout.entrances)
                add(entrance.path, EntranceTiles(entrance));
            return occupant;
        }

        class RideChecker
        {
        public:
            RideChecker(const ParkLayout& layout, ErrorSink& errors)
                : _layout(layout)
                , _errors(errors)
                , _occupant(Occupants(layout))
            {
            }

            void check(const LayoutRide& ride, size_t index)
            {
                const auto path = IndexPath("$.rides", index);
                const auto laid = LayTrack(ride.track);
                std::vector<TileCoordsXY> trackTiles;
                std::vector<TileCoordsXY> stationTiles;
                bool isTrackReported = false;
                for (size_t k = 0; k < laid.size(); k++)
                {
                    for (const auto& tile : TrackPieceTiles(laid[k].type, laid[k].cursor))
                    {
                        if (!isTrackReported)
                            isTrackReported = reportTile(IndexPath(path + ".track.pieces", k), "the piece", tile);
                        trackTiles.push_back(tile);
                        if (IsStation(laid[k].type))
                            stationTiles.push_back(tile);
                    }
                }
                checkDoor(path + ".entrance", "the entrance", ride.entrance, trackTiles, stationTiles);
                checkDoor(path + ".exit", "the exit", ride.exit, trackTiles, stationTiles);
                if (ride.entrance == ride.exit)
                    _errors.add(path + ".exit", "the exit is on the entrance's tile " + TileName(ride.exit));
            }

        private:
            bool isUsable(const TileCoordsXY& tile) const
            {
                return tile.x >= 1 && tile.y >= 1 && tile.x <= _layout.width - 2 && tile.y <= _layout.height - 2;
            }

            bool isOwned(const TileCoordsXY& tile) const
            {
                return _layout.ownAll
                    && std::none_of(_layout.unown.begin(), _layout.unown.end(), [&](const TileRect& rect) { return Contains(rect, tile); });
            }

            // Reports the first thing wrong with `what` standing on `tile`; true when something was.
            bool reportTile(const std::string& path, const std::string& what, const TileCoordsXY& tile)
            {
                if (!isUsable(tile))
                {
                    _errors.add(path, what + " covers tile " + TileName(tile) + ", which is off the usable map");
                    return true;
                }
                if (!isOwned(tile))
                {
                    _errors.add(path, what + " stands on land the park does not own, at tile " + TileName(tile));
                    return true;
                }
                if (const auto it = _occupant.find(Key(tile)); it != _occupant.end())
                {
                    _errors.add(path, what + " stands on " + it->second + " at tile " + TileName(tile));
                    return true;
                }
                return false;
            }

            void checkDoor(
                const std::string& path, const std::string& what, const TileCoordsXY& tile, const std::vector<TileCoordsXY>& trackTiles,
                const std::vector<TileCoordsXY>& stationTiles)
            {
                if (reportTile(path, what, tile))
                    return;
                if (std::find(trackTiles.begin(), trackTiles.end(), tile) != trackTiles.end())
                {
                    _errors.add(path, what + " at tile " + TileName(tile) + " is on the ride's own track");
                    return;
                }
                const bool isBesideStation = std::any_of(stationTiles.begin(), stationTiles.end(), [&tile](const TileCoordsXY& station) {
                    return std::abs(station.x - tile.x) + std::abs(station.y - tile.y) == 1;
                });
                if (!isBesideStation)
                    _errors.add(path, what + " at tile " + TileName(tile) + " is not beside a station piece");
            }

            const ParkLayout& _layout;
            ErrorSink& _errors;
            std::map<int64_t, std::string> _occupant;
        };
    } // namespace

    std::vector<LaidPiece> LayTrack(const LayoutTrack& track)
    {
        std::vector<LaidPiece> laid;
        if (track.pieces.empty())
            return laid;
        // The cursor carries the height the track enters at; the first piece's base is `z`.
        const auto zBegin = TrackMetadata::GetTrackElementDescriptor(track.pieces.front()).coordinates.zBegin;
        TrackCursor cursor{ { track.start.toCoordsXY(), track.z * kCoordsZStep + zBegin }, track.direction };
        for (const auto piece : track.pieces)
        {
            laid.push_back({ piece, cursor });
            const auto next = NextTrackCursor(piece, cursor);
            if (!next.has_value())
                break;
            cursor = *next;
        }
        return laid;
    }

    std::vector<TileCoordsXY> RideTiles(const ParkLayout& layout)
    {
        std::vector<TileCoordsXY> tiles;
        for (const auto& ride : layout.rides)
        {
            for (const auto& piece : LayTrack(ride.track))
            {
                const auto pieceTiles = TrackPieceTiles(piece.type, piece.cursor);
                tiles.insert(tiles.end(), pieceTiles.begin(), pieceTiles.end());
            }
            tiles.push_back(ride.entrance);
            tiles.push_back(ride.exit);
        }
        return tiles;
    }

    void ValidateRides(const ParkLayout& layout, ErrorSink& errors)
    {
        if (layout.rides.empty())
            return;
        RideChecker checker(layout, errors);
        for (size_t i = 0; i < layout.rides.size(); i++)
            checker.check(layout.rides[i], i);
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
