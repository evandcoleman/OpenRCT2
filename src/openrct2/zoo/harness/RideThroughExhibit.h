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

    // `extraRamp` more up25 (and down25) pieces on each ramp lift the high flats 16 per piece, and lengthen sides B and D
    // to match (the hanging rides need it: their cars hang below the track, M19 D-2906).
    inline std::vector<TrackElemType> MonorailLoopPieces(int32_t flatsA, int32_t overFlats, int32_t extraRamp = 0)
    {
        using T = TrackElemType;
        std::vector<T> pieces = { T::beginStation, T::middleStation, T::endStation };
        const auto flats = [&pieces](int32_t n) {
            for (int32_t i = 0; i < n; i++)
                pieces.push_back(T::flat);
        };
        flats(flatsA);
        pieces.push_back(T::rightQuarterTurn3Tiles);
        pieces.push_back(T::flatToUp25);
        pieces.insert(pieces.end(), 2 + extraRamp, T::up25);
        pieces.push_back(T::up25ToFlat);
        flats(overFlats);
        pieces.push_back(T::flatToDown25);
        pieces.insert(pieces.end(), 2 + extraRamp, T::down25);
        pieces.push_back(T::down25ToFlat);
        pieces.push_back(T::rightQuarterTurn3Tiles);
        flats(3 + flatsA);
        pieces.push_back(T::rightQuarterTurn3Tiles);
        flats(8 + overFlats + 2 * extraRamp);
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
        zebrasUnderTrack, // the zebras live under the ride
        grassUnderTrack,  // the same fence under the ride, no animals: no enclosure
        zebrasFarAway,    // the zebras live in a pen nothing on the ride sees
    };

    // The rides that cross the pen (M19). The suspended monorail runs the monorail's loop; the chairlift is a straight
    // line over the pen with a station at each end.
    enum class RideThroughRide : uint8_t
    {
        monorail,
        suspendedMonorail,
        chairlift,
        // The zoo's own monorail, the same layout as `monorail` (M22b, D-3207); open mode's only monorail.
        zooMonorail,
    };

    // The ride-through monorail is RCT2's (D-3226); `zooMonorail` is the zoo's own, for the open-mode tests. The hanging
    // rides are RCT2's.
    constexpr std::string_view RideObjectOf(RideThroughRide ride)
    {
        switch (ride)
        {
            case RideThroughRide::suspendedMonorail:
                return "rct2.ride.smono";
            case RideThroughRide::chairlift:
                return "rct2.ride.clift1";
            case RideThroughRide::zooMonorail:
                return "zoo.ride.monorail";
            case RideThroughRide::monorail:
                break;
        }
        return "rct2.ride.mono1";
    }

    // The suspended monorail's loop is the monorail's with a steeper climb: its car hangs 10 below the track, so the high
    // flats go to ground + 64 (a zebra's 32 plus 16 of headroom, plus the drop, in 16s). Its station is a tile nearer the
    // bottom of the map to keep the pen where it is.
    constexpr int32_t kHangingClimbZ = kClimbZ + 16;
    constexpr int32_t kHangingStationShift = 1;
    inline std::vector<TrackElemType> SuspendedMonorailLoopPieces(int32_t flatsA, int32_t overFlats)
    {
        return MonorailLoopPieces(flatsA, overFlats, 1);
    }

    // The chairlift line (M19): a three-piece station, the climb (to ground + 64, the chair hangs 3 below), `kRideThroughOverFlats` high flats over the pen,
    // the descent and a second station, laid heading -y from `kChairliftStationA` along x = 12 so its high flats
    // cover the pen's y 19..24 as the monorail's side B does. Each station takes an entrance and an exit on either side
    // of its middle piece.
    constexpr Direction kChairliftDirection = 3;
    constexpr TileCoordsXY kChairliftStationA{ 12, 32 }; // the near station's first piece; its middle is on y 31
    constexpr TileCoordsXY kChairliftStationBMiddle{ 12, 12 };
    constexpr TileCoordsXY kChairliftStationAMiddle{ 12, 31 };
    constexpr TileCoordsXY kChairliftRidersFrom{ 10, 34 };

    inline std::vector<TrackElemType> ChairliftLinePieces()
    {
        using T = TrackElemType;
        std::vector<T> pieces = { T::beginStation, T::middleStation, T::endStation, T::flatToUp25,
                                  T::up25,         T::up25,          T::up25,       T::up25ToFlat };
        for (int32_t i = 0; i < kRideThroughOverFlats; i++)
            pieces.push_back(T::flat);
        pieces.insert(
            pieces.end(),
            { T::flatToDown25, T::down25, T::down25, T::down25, T::down25ToFlat, T::beginStation, T::middleStation,
              T::endStation });
        return pieces;
    }

    // Lays out the ride-through park on `builder` (land, fence, paths, the open ride and the zebras) and sends
    // `riders` guests to the ride. The caller finishes it.
    inline ScriptedParkBuilder& BuildRideThrough(
        ScriptedParkBuilder& builder, RideThroughPen pen, uint32_t riders, RideThroughRide ride = RideThroughRide::monorail)
    {
        constexpr uint8_t kLandHeight = 14;
        const bool far = pen == RideThroughPen::zebrasFarAway;
        const int32_t mapSize = kRideThroughMapSize + (ride == RideThroughRide::suspendedMonorail ? kHangingStationShift : 0);
        builder.map(mapSize, mapSize)
            .flatLand(kLandHeight)
            .ownAll()
            .fenceRect(far ? kFarPenFrom : kRideThroughPenFrom, far ? kFarPenTo : kRideThroughPenTo, "zoo.wall.fence_steel");
        constexpr int32_t kGroundZ = kLandHeight * kCoordsZStep;
        TileCoordsXY ridersFrom = kRideThroughRidersFrom;
        if (ride == RideThroughRide::chairlift)
        {
            ridersFrom = kChairliftRidersFrom;
            builder.pathLine({ 10, 31 }, kChairliftRidersFrom)
                .pathLine({ 11, 33 }, { 14, 33 })
                .pathLine({ 14, 31 }, { 14, 32 })
                .pathLine({ 10, 12 }, { 10, 12 })
                .pathLine({ 14, 12 }, { 14, 12 })
                .ride(RideObjectOf(ride))
                .trackRun(ChairliftLinePieces(), kChairliftStationA, kChairliftDirection, kGroundZ)
                .rideEntrance({ kChairliftStationAMiddle.x - 1, kChairliftStationAMiddle.y })
                .rideExit({ kChairliftStationAMiddle.x + 1, kChairliftStationAMiddle.y })
                .rideEntrance({ kChairliftStationBMiddle.x - 1, kChairliftStationBMiddle.y })
                .rideExit({ kChairliftStationBMiddle.x + 1, kChairliftStationBMiddle.y })
                .openRide();
        }
        else
        {
            const bool hangs = ride == RideThroughRide::suspendedMonorail;
            const int32_t shift = hangs ? kHangingStationShift : 0;
            const TileCoordsXY station{ kRideThroughStation.x, kRideThroughStation.y + shift };
            ridersFrom = { kRideThroughRidersFrom.x, kRideThroughRidersFrom.y + shift };
            if (ride == RideThroughRide::zooMonorail)
                builder.openArtOnly(true); // D-3471
            builder.pathLine({ 6, 32 + shift }, { 8, 32 + shift })
                .pathLine({ 6, 33 + shift }, ridersFrom)
                .ride(RideObjectOf(ride))
                .trackRun(
                    hangs ? SuspendedMonorailLoopPieces(kRideThroughFlatsA, kRideThroughOverFlats)
                          : MonorailLoopPieces(kRideThroughFlatsA, kRideThroughOverFlats),
                    station, kLoopDirection, kGroundZ)
                .rideEntrance(station + kOutside)
                .rideExit({ station.x + 2, station.y + kOutside.y })
                .openRide();
        }
        if (pen != RideThroughPen::grassUnderTrack)
            for (const auto& tile : far ? kFarPenZebras : kRideThroughZebras)
                builder.animal(tile, "zoo.animal.zebra");
        return builder.boardRiders(ridersFrom, riders);
    }
} // namespace OpenRCT2::Zoo
