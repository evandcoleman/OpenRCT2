/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../ride/RideTypes.h"
#include "../../ride/ted/TrackElemType.h"

#include <span>

/**
 * The ride types and track pieces the zoo has open art for (M22, D-3202, D-3204). Track, supports, floors, fences and
 * station art are painted from fixed g1 slots by upstream paint code; the zoo's open base graphics fill exactly the slots
 * these pieces paint, which the paint-coverage test (ZooOpenTrackCoverageTests) proves. A ride type joins this list
 * in the commit whose coverage test passes. The list is compiled in, so every peer agrees on it (D-2825).
 */
namespace OpenRCT2::Zoo
{
    // The ride types whose every offered piece has open art.
    [[nodiscard]] std::span<const ride_type_t> OpenTrackRideTypes();

    [[nodiscard]] bool IsOpenTrackRideType(ride_type_t rideType);

    // The pieces with open art for an open ride type; empty for any other type.
    [[nodiscard]] std::span<const TrackElemType> OpenTrackPieces(ride_type_t rideType);

    // Whether `piece` of `rideType` has open art: the type is open and the piece is one of its open pieces.
    [[nodiscard]] bool IsOpenTrackPieceAllowed(ride_type_t rideType, TrackElemType piece);
} // namespace OpenRCT2::Zoo
