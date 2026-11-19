/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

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
    [[nodiscard]] std::vector<TileCoordsXY> FindServiceObjectsOnFootings(const GameState_t& gameState, const IEnclosureMapView& view, const PenEvidence& evidence);
} // namespace OpenRCT2::Zoo
