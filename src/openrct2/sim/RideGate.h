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

/**
 * Ride gates (PLAN 3, M8, D-1803). A sim module may hide rides in a park it owns: ride construction,
 * ride research and ride objectives are then bypassed, while existing rides keep running. Each gate is a
 * pure predicate here so it can be tested without a UI; with no module, or in a park no module owns,
 * every gate returns upstream's answer.
 */
namespace OpenRCT2::Sim
{
    // Whether the context's sim modules hide rides in this park. False with no context.
    [[nodiscard]] bool RidesHidden(const GameState_t& gameState);
} // namespace OpenRCT2::Sim
