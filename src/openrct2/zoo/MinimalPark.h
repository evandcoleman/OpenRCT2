/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../world/Location.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct IContext;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    struct MinimalParkOptions
    {
        TileCoordsXY mapSize{ 32, 32 };
        int32_t pathLength{ 5 };
    };

    struct MinimalParkResult
    {
        bool success{};
        std::string error;
        std::vector<TileCoordsXY> pathTiles;
    };

    /**
     * Builds a blank, flat park in-place: a fresh map of the requested size, the
     * minimum object set (all present in OpenRCT2's open objects package), and a
     * straight line of footpath through the middle. Needs no RCT2 data when run
     * headless with no graphics. Leaves the game in the playing scene.
     */
    MinimalParkResult CreateMinimalPark(IContext& context, GameState_t& gameState, const MinimalParkOptions& options);
} // namespace OpenRCT2::Zoo
