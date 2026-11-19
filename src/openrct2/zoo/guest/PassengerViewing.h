/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdint>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    class EnclosureAttractionProvider;

    // How often riders look out of the cars (D-2807), in ticks.
    constexpr uint32_t kPassengerViewInterval = 32;

    /**
     * Riders watch the animals from the ride (M18, D-2807): every car with riders within one tile of an occupied pen
     * gives each rider a ride view of it (EnclosureAttractionProvider::viewFromRide), under the shared cooldown. Cars
     * are visited in entity order and each looks at the first pen in its 3x3 neighbourhood, row by row, so the result
     * is deterministic. Does nothing in a park with no enclosures.
     */
    void UpdatePassengerViewing(GameState_t& gameState, EnclosureAttractionProvider& attractions);
} // namespace OpenRCT2::Zoo
