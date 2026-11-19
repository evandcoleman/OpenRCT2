/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M18: the ride-through exhibit, laid out by ScriptedParkBuilder. The ride tests and the m18 showcase tour build the
// same park from here.

#include "../../ride/ted/TrackElemType.h"
#include "../../world/Location.hpp"
#include "ScriptedParkBuilder.h"

#include <array>
#include <vector>

// M18: the monorail loop the ride fixtures build. Four sides joined by four right-hand 3-tile quarter turns:
//   A: the station (three pieces) and `flatsA` flat pieces, on the ground;
//   B: a climb of `kClimbZ` (four pieces), `overFlats` flat pieces up there, and the matching descent;
//   C: as A, all flat; D: as B, all flat on the ground.
// Laid from the station heading `kLoopDirection` (+x), the right-hand turns take it toward -y: the loop's inside is the
// -y side of the station, and its entrance and exit go on the +y side (`kOutside`). It closes where it began.
namespace OpenRCT2::Zoo
{
    constexpr int32_t kClimbZ = 48; // flatToUp25 + up25 + up25 + up25ToFlat
    constexpr Direction kLoopDirection = 2;
    constexpr TileCoordsXY kOutside{ 0, 1 };

    inline std::vector<TrackElemType> MonorailLoopPieces(int32_t flatsA, int32_t overFlats)
    {
        using T = TrackElemType;
        std::vector<T> pieces = { T::beginStation, T::middleStation, T::endStation };
        const auto flats = [&pieces](int32_t n) {
            for (int32_t i = 0; i < n; i++)
                pieces.push_back(T::flat);
        };
        flats(flatsA);
        pieces.push_back(T::rightQuarterTurn3Tiles);
        pieces.insert(pieces.end(), { T::flatToUp25, T::up25, T::up25, T::up25ToFlat });
        flats(overFlats);
        pieces.insert(pieces.end(), { T::flatToDown25, T::down25, T::down25, T::down25ToFlat });
        pieces.push_back(T::rightQuarterTurn3Tiles);
        flats(3 + flatsA);
        pieces.push_back(T::rightQuarterTurn3Tiles);
        flats(8 + overFlats);
        pieces.push_back(T::rightQuarterTurn3Tiles);
        return pieces;
    }

    // The ride-through layout (M18 steps 10 and 11) on a 36x36 map: MonorailLoopPieces(2, 6) from the station on
    // (6, 30). Side B runs along x = 12; its six high flats (ground + kClimbZ) cover y 19..24 (the ramps end at
    // ground + 40 on y 18 and 25), over a 6x6 pen at x 9..14, y 19..24 whose footings are (12, 20) and (12, 24). The
    // entrance and exit are on (6, 31) and (8, 31), with a path from (6, 32) to (8, 32) and on down to (6, 34), where
    // riders start.
    constexpr int32_t kRideThroughMapSize = 36;
    constexpr int32_t kRideThroughFlatsA = 2;
    constexpr int32_t kRideThroughOverFlats = 6;
    constexpr TileCoordsXY kRideThroughStation{ 6, 30 };
    constexpr TileCoordsXY kRideThroughPenFrom{ 9, 19 };
    constexpr TileCoordsXY kRideThroughPenTo{ 14, 24 };
    constexpr TileCoordsXY kRideThroughRidersFrom{ 6, 34 };
    // A pen of the same size well clear of the loop: nothing on the ride sees it.
    constexpr TileCoordsXY kFarPenFrom{ 22, 19 };
    constexpr TileCoordsXY kFarPenTo{ 27, 24 };
    constexpr std::array<TileCoordsXY, 4> kRideThroughZebras = { TileCoordsXY{ 10, 20 }, { 13, 23 }, { 14, 21 }, { 10, 23 } };
    constexpr std::array<TileCoordsXY, 4> kFarPenZebras = { TileCoordsXY{ 23, 20 }, { 26, 23 }, { 27, 21 }, { 23, 23 } };

    enum class RideThroughPen : uint8_t
    {
        zebrasUnderTrack, // the zebras live under the monorail
        grassUnderTrack,  // the same fence under the monorail, no animals: no enclosure
        zebrasFarAway,    // the zebras live in a pen nothing on the ride sees
    };

    // Lays out the ride-through park on `builder` (land, fence, paths, the open monorail and the zebras) and sends
    // `riders` guests to the monorail. The caller finishes it.
    inline ScriptedParkBuilder& BuildRideThrough(ScriptedParkBuilder& builder, RideThroughPen pen, uint32_t riders)
    {
        constexpr uint8_t kLandHeight = 14;
        const bool far = pen == RideThroughPen::zebrasFarAway;
        builder.map(kRideThroughMapSize, kRideThroughMapSize)
            .flatLand(kLandHeight)
            .ownAll()
            .fenceRect(far ? kFarPenFrom : kRideThroughPenFrom, far ? kFarPenTo : kRideThroughPenTo, "zoo.wall.fence_steel")
            .pathLine({ 6, 32 }, { 8, 32 })
            .pathLine({ 6, 33 }, kRideThroughRidersFrom)
            .ride("rct2.ride.mono1")
            .trackRun(
                MonorailLoopPieces(kRideThroughFlatsA, kRideThroughOverFlats), kRideThroughStation, kLoopDirection,
                kLandHeight * kCoordsZStep)
            .rideEntrance(kRideThroughStation + kOutside)
            .rideExit({ kRideThroughStation.x + 2, kRideThroughStation.y + kOutside.y })
            .openRide();
        if (pen != RideThroughPen::grassUnderTrack)
            for (const auto& tile : far ? kFarPenZebras : kRideThroughZebras)
                builder.animal(tile, "zoo.animal.zebra");
        return builder.boardRiders(kRideThroughRidersFrom, riders);
    }
} // namespace OpenRCT2::Zoo
