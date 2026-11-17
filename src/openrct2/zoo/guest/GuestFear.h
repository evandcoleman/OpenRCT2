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
    // Guests within this many tiles (each way) of an escaped animal are frightened (D-1006).
    constexpr int32_t kFearRadiusTiles = 1;
    // Each escaped animal checks for guests once every 16 ticks, staggered by entity id.
    constexpr uint32_t kFearPeriodMask = 15;
    // Happiness (and happiness target) a fright costs.
    constexpr uint8_t kFearHappinessPenalty = 40;

    /**
     * Escaped (unhoused) animals frighten guests in the park near them: the guest gains the
     * "scaredByAnimal" thought and loses happiness. A guest still holding that thought is not
     * frightened again, so one escape can't drain the same guest every check. No randomness.
     */
    void ScareGuestsNearEscapedAnimals(GameState_t& gameState);
} // namespace OpenRCT2::Zoo
