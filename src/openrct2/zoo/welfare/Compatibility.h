/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../ZooState.h"

#include <cstdint>
#include <functional>
#include <span>

namespace OpenRCT2::Zoo
{
    struct HabitatPreferences;

    /**
     * Two species may share an enclosure when they share a compatibility group, or when either
     * lists none (D-14xx). The groups are the species' own tags (african_savanna, herbivore, ...);
     * the engine only compares them, so new groups need no code.
     */
    [[nodiscard]] bool AreCompatible(const HabitatPreferences& a, const HabitatPreferences& b);

    // Whether two loaded species get on (a species always gets on with its own kind).
    using CompatibilityLookup = std::function<bool(ObjectEntryIndex, ObjectEntryIndex)>;

    /**
     * The social need an animal of `species` eases toward: 255 x the share of its housemates (the
     * other animals in `residents`, one enclosure's census) it gets on with; 255 with no housemates.
     */
    [[nodiscard]] uint8_t SocialTarget(
        ObjectEntryIndex species, std::span<const SpeciesHeadcount> residents, const CompatibilityLookup& compatible);
} // namespace OpenRCT2::Zoo
