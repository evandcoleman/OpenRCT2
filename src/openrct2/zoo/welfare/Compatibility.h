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
    class AnimalObject;
    using SpeciesLookup = std::function<const AnimalObject*(ObjectEntryIndex)>;

    /**
     * Two species may share an enclosure when they share a compatibility group, or when either
     * lists none (D-14xx). The groups are the species' own tags (african_savanna, herbivore, ...);
     * the engine only compares them, so new groups need no code.
     */
    [[nodiscard]] bool AreCompatible(const HabitatPreferences& a, const HabitatPreferences& b);

    // Whether two loaded species get on (a species always gets on with its own kind).
    using CompatibilityLookup = std::function<bool(ObjectEntryIndex, ObjectEntryIndex)>;

    // The welfare scoring's rule for two species by entry index: they get on when either is not loaded (unknown species
    // never fight) or their preferences are compatible. The habitat tab (D-3490) asks the same lookup.
    [[nodiscard]] CompatibilityLookup MakeCompatibilityLookup(const SpeciesLookup& species);

    /**
     * The social need an animal of `species` eases toward: 255 x the share of its housemates (the
     * other animals in `residents`, one enclosure's census) it gets on with; 255 with no housemates.
     */
    /**
     * M21 (D-3106): how at ease a colony species is with this many of its own kind in the pen (itself included): 255 once
     * there are `groupMin`, scaled up to it, and scaled down again past `groupMax` (255 x max / own). 255 when it has no
     * group need (`groupMin` 0).
     */
    [[nodiscard]] uint8_t GroupScore(uint32_t own, uint8_t groupMin, uint8_t groupMax);

    [[nodiscard]] uint8_t SocialTarget(
        ObjectEntryIndex species, std::span<const SpeciesHeadcount> residents, const CompatibilityLookup& compatible);
} // namespace OpenRCT2::Zoo
