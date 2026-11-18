/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/world/Location.hpp>
#include <vector>

// M18: the monorail loop the ride fixtures build. Four sides joined by four right-hand 3-tile quarter turns:
//   A: the station (three pieces) and `flatsA` flat pieces, on the ground;
//   B: a climb of `kClimbZ` (four pieces), `overFlats` flat pieces up there, and the matching descent;
//   C: as A, all flat; D: as B, all flat on the ground.
// Laid from the station heading `kLoopDirection` (+x), the right-hand turns take it toward -y: the loop's inside is the
// -y side of the station, and its entrance and exit go on the +y side (`kOutside`). It closes where it began.
namespace OpenRCT2::ZooTest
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
} // namespace OpenRCT2::ZooTest
