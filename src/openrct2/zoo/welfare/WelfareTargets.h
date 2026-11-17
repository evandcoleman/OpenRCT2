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
#include "../object/AnimalObject.h"

#include <functional>
#include <span>
#include <string_view>
#include <vector>

namespace OpenRCT2::Zoo
{
    // The loaded entry index of a terrain surface object, kObjectEntryIndexNull when it isn't loaded.
    using SurfaceIndexLookup = std::function<ObjectEntryIndex(std::string_view identifier)>;

    // Looks the surface up in the context's object manager.
    ObjectEntryIndex LoadedSurfaceIndex(std::string_view identifier);

    /**
     * Habitat and social targets for every (enclosure, species) pair in `census` (sorted the same
     * way). A pair whose species isn't loaded or whose enclosure has no habitat scan is skipped, so
     * its animals keep their needs where they are. Pure given the lookups.
     */
    [[nodiscard]] std::vector<SpeciesWelfareTargets> ComputeWelfareTargets(
        std::span<const EnclosureHabitat> habitats, std::span<const SpeciesHeadcount> census, const SpeciesLookup& species,
        const SurfaceIndexLookup& surfaces);
} // namespace OpenRCT2::Zoo
