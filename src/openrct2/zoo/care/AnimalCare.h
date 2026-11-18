/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    /**
     * The game side of the care rules (D-2101): reads and writes Animal entities, in entity list order.
     *
     * After a load (D-2104): a carer must be a staff member at work off the path (PeepState::tendingEnclosure);
     * otherwise, or when an animal in care has no carer at all, the animal is let go where it stands
     * (Animal::releaseFromCarer). Draws no randomness and moves nothing.
     */
    void SanitiseCareOnLoad(GameState_t& gameState);
} // namespace OpenRCT2::Zoo
