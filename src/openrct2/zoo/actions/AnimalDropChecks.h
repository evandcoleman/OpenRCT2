/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../actions/GameActionResult.h"
#include "../../localisation/StringIdType.h"
#include "../../object/ObjectTypes.h"
#include "../../world/Location.hpp"

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    // Whether an animal may stand somewhere, and if not why: the refusal the actions turn into their error message.
    struct DropVerdict
    {
        GameActions::Status status{ GameActions::Status::ok };
        StringId message{ kStringIdNone };

        [[nodiscard]] bool ok() const
        {
            return status == GameActions::Status::ok;
        }
    };

    /**
     * The checks buying an animal (AnimalPlaceAction) and dropping a picked-up one (AnimalMoveAction) share, so a drop
     * can never get past what a purchase would refuse (D-3483). The site: on the map and owned (or sandbox).
     */
    [[nodiscard]] DropVerdict CheckDropSite(const GameState_t& gameState, const CoordsXY& loc);

    /**
     * The enclosure: a pen interior tile whose region is fully enclosed, of the exhibit kind the species lives in, with
     * no path and no footing. Re-detects the region, as the registry may be stale until the next zoo tick.
     */
    [[nodiscard]] DropVerdict CheckDropEnclosure(GameState_t& gameState, const TileCoordsXY& tile, ObjectEntryIndex species);
} // namespace OpenRCT2::Zoo
