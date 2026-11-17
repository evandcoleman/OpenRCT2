/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <string>

namespace OpenRCT2
{
    struct GameState_t;
    struct IContext;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    struct DemoParkResult
    {
        bool success{};
        std::string error;
        int animals{};
        int staff{};
    };

    /**
     * A small open zoo for screenshots and demos: spawn path, park entrance, a path loop around a fenced
     * enclosure with capybaras inside and a staff member on the paths. Guests arrive as the park runs.
     * Built through ScriptedParkBuilder, so it needs no RCT2 data (use ZOO_NO_RCT2 for graphics).
     */
    DemoParkResult CreateDemoPark(IContext& context, GameState_t& gameState);
} // namespace OpenRCT2::Zoo
