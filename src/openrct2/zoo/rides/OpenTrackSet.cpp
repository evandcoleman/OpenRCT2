/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "OpenTrackSet.h"

#include "../../ride/Ride.h"

#include <algorithm>
#include <array>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // M22a: the carousel. M22b: the monorail, with the D-3202 pieces (D-3204: it joined in the commit whose
        // coverage test went green). M22c adds the miniature railway.
        constexpr std::array<ride_type_t, 2> kOpenTrackRideTypes = { RIDE_TYPE_MERRY_GO_ROUND, RIDE_TYPE_MONORAIL };

        constexpr std::array<TrackElemType, 1> kCarouselPieces = { TrackElemType::flatTrack3x3 };

        // D-3202: the monorail's pieces (the railway's are the same set).
        constexpr std::array<TrackElemType, 12> kMonorailPieces = {
            TrackElemType::beginStation,
            TrackElemType::middleStation,
            TrackElemType::endStation,
            TrackElemType::flat,
            TrackElemType::leftQuarterTurn3Tiles,
            TrackElemType::rightQuarterTurn3Tiles,
            TrackElemType::flatToUp25,
            TrackElemType::up25,
            TrackElemType::up25ToFlat,
            TrackElemType::flatToDown25,
            TrackElemType::down25,
            TrackElemType::down25ToFlat,
        };
    } // namespace

    std::span<const ride_type_t> OpenTrackRideTypes()
    {
        return kOpenTrackRideTypes;
    }

    bool IsOpenTrackRideType(ride_type_t rideType)
    {
        return std::ranges::find(kOpenTrackRideTypes, rideType) != kOpenTrackRideTypes.end();
    }

    std::span<const TrackElemType> OpenTrackPieces(ride_type_t rideType)
    {
        switch (rideType)
        {
            case RIDE_TYPE_MERRY_GO_ROUND:
                return kCarouselPieces;
            case RIDE_TYPE_MONORAIL:
                return kMonorailPieces;
            default:
                return {};
        }
    }

    bool IsOpenTrackPieceAllowed(ride_type_t rideType, TrackElemType piece)
    {
        if (!IsOpenTrackRideType(rideType))
            return false;
        const auto pieces = OpenTrackPieces(rideType);
        return std::ranges::find(pieces, piece) != pieces.end();
    }
} // namespace OpenRCT2::Zoo
