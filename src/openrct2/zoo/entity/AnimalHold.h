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

#include <cstdint>

namespace OpenRCT2::Zoo
{
    // Which player has picked which animal up (animal moves, D-3480). Upstream keeps the same on the network's Player
    // (Player::pickupPeep). Every peer builds it from the actions it runs, it is never saved, and only the server reads
    // it, to put a disconnected player's animals back (ReleaseHoldsOf).
    struct AnimalHold
    {
        int32_t player{ -1 };
        EntityId animal{ EntityId::GetNull() };

        bool operator==(const AnimalHold&) const = default;
    };
} // namespace OpenRCT2::Zoo
