/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../management/Research.h"

#include <string_view>

struct GameState_t;

namespace OpenRCT2::Zoo
{
    // The one-member scenery group that holds the encounter hatch (M23, D-3315).
    constexpr std::string_view kEncountersGroupId = "zoo.scenery_group.encounters";

    // The research category the group files under while the park hides rides (D-3315): the water bit, which a zoo
    // park never uses for rides. The window labels it "Care & enrichment".
    constexpr ResearchCategory kCareResearchCategory = ResearchCategory::water;

    // Whether `item` is the scenery group of the encounter hatch.
    [[nodiscard]] bool IsEncountersGroupItem(const ResearchItem& item);

    // Whether the park's research lists (invented or not) hold the encounters group. Without it the care category has
    // nothing to show, so the window has no row for it.
    [[nodiscard]] bool HasEncountersResearch(const GameState_t& gameState);
} // namespace OpenRCT2::Zoo
