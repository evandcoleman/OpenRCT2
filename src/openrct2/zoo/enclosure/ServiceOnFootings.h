/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../Identifiers.h"
#include "../../world/Location.hpp"

#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    class IEnclosureMapView;
    struct PenEvidence;

    /**
     * Tiles where a trough already stands on a ride support footing inside a pen: placed before M19 refused it, or
     * built before the track arrived (D-2908). Row-major. Read-only: an old save keeps what it has, and the load only
     * logs these.
     */
    // Whether a water trough, the one service object placed by hand, stands on `tile` (D-2905).
    [[nodiscard]] bool HasTroughAt(const TileCoordsXY& tile);

    // A hanging ride whose car is inside a pen: at `tile` its track clears the pen by its base but not by its car.
    struct HangingRideInPen
    {
        RideId ride;
        TileCoordsXY tile;
    };

    /**
     * Hanging rides whose cars hang into a pen, the first such tile of each ride, in ride order. A suspended monorail
     * or chairlift built at the clearance of the M18 rule (base as underside) is one: the measured drop (D-2906) put
     * its car inside the pen, so the pen breaks. There is no migration; the load only logs these, naming the ride and
     * the pen.
     */
    [[nodiscard]] std::vector<HangingRideInPen> FindHangingRidesInPens(
        const GameState_t& gameState, const IEnclosureMapView& view, const PenEvidence& evidence);

    [[nodiscard]] std::vector<TileCoordsXY> FindServiceObjectsOnFootings(const GameState_t& gameState, const IEnclosureMapView& view, const PenEvidence& evidence);
} // namespace OpenRCT2::Zoo
