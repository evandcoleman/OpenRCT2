/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdint>

namespace OpenRCT2::Zoo
{
    /**
     * How far into flooded tiles a walker goes (D-3590). Keepers, vets and species with no swim gait are `dry`: they
     * never stand on a flooded tile and drink from its edge. A wading species (the flamingo) stands in shallow water
     * in its wade pose (drawn in the swim slot, D-3652) and keeps out of the deep end. A swimmer (the otter, the penguin) goes anywhere.
     */
    enum class WaterAccess : uint8_t
    {
        dry,
        wade,
        swim,
    };
} // namespace OpenRCT2::Zoo
