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

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct IContext;
    struct IObjectManager;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    constexpr std::string_view kPathSurfaceObject = "rct2.footpath_surface.tarmac";
    constexpr std::string_view kPathRailingsObject = "rct2.footpath_railings.wood";
    // D-3530: the queue surface a scripted queueLine() lays, one of the four the starters offer.
    constexpr std::string_view kQueueSurfaceObject = "rct2.footpath_surface.queue_blue";
    // D-3530: RCT2's four queue lines. Every shipped park loads all of them, so the Footpath window's queue button always
    // has something to list; a park that loads none leaves the player unable to place a queue line.
    constexpr std::array<std::string_view, 4> kQueueSurfaceObjects{
        "rct2.footpath_surface.queue_blue",
        "rct2.footpath_surface.queue_red",
        "rct2.footpath_surface.queue_green",
        "rct2.footpath_surface.queue_yellow",
    };

    /**
     * Unloads everything, then loads kMinimumRequiredObjects, the minimal-park set
     * (path, railings, peep names, peep animations) and `extra`. Returns an error
     * message naming the first missing object, or an empty string.
     */
    std::string LoadMinimalParkObjects(IObjectManager& objectManager, std::span<const std::string_view> extra = {});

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
