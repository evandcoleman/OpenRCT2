/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../harness/ScriptedParkBuilder.h"
#include "ParkLayout.h"

#include <string>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct IContext;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo::Layout
{
    struct LayoutBuildResult
    {
        ScriptedParkResult park;
        // The JSON path of the element being built when the first step failed (`$.pens[3].animals[0]`); empty on
        // success. `park.error` has the builder's message.
        std::string errorPath;

        bool success() const
        {
            return park.success;
        }
    };

    /**
     * Builds the park a validated layout describes (D-3709), through ScriptedParkBuilder, so every change is a GameAction.
     * The phases run in a fixed order that mirrors BuildStarterScenario: seed, map and terrain; ownership, entrance,
     * paths and spawns; scenario info, objective, objects and scenery groups; water; each pen in file order (pool, fence or
     * glass, habitat, animals, gate); each ride in file order (M30: its track piece by piece, entrance, exit, name, price,
     * open); scenery, path additions and shops; staff; entrance fee, research and funding;
     * finances, open and finish. When it is done, every pen must read back as one enclosure of exactly its own tiles
     * (D-3706), or the build fails with the pen's path.
     *
     * M31 S10: with `openOnEntrance`, the park's saved view is centred on its first entrance instead of the map's north
     * corner. Only the parks saved for play ask for it (WriteLayoutPark); the pins that digest a built park do not.
     */
    [[nodiscard]] LayoutBuildResult BuildLayoutPark(
        GameState_t& gameState, IContext& context, const ParkLayout& layout, bool openOnEntrance = false);

    /**
     * Parses, validates and builds the layout at `layoutPath` and saves the park to `outPath`, as the starter scenarios are
     * saved, opening on the first entrance (M31 S10). Returns every error found (empty on success). Nothing is left behind on failure: the park is written to
     * `<outPath>.tmp` and moved into place only once it is whole (D-3710).
     */
    [[nodiscard]] std::vector<LayoutError> WriteLayoutPark(
        IContext& context, const std::string& layoutPath, const std::string& outPath);
} // namespace OpenRCT2::Zoo::Layout
