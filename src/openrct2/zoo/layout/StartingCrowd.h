/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../world/Location.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace OpenRCT2::Zoo::Layout
{
    // D-3792: where a layout's starting crowd stands. Pure: no map, no game RNG; the same request plans the same spots.

    // Where a guest is put inside its path tile, in world units from the tile's corner: clear of the tile edges, and
    // different for each guest, so guests on one tile do not overlap.
    constexpr int32_t kCrowdOffsetMin = 8;
    constexpr int32_t kCrowdOffsetSpan = 16;

    struct CrowdSpot
    {
        // The path element: its tile and base height in land-height units.
        TileCoordsXYZ node;
        int32_t offsetX{};
        int32_t offsetY{};

        bool operator==(const CrowdSpot&) const = default;
    };

    // `count` spots over `candidates` (in any order, duplicates once), drawn from the layout seed. The candidates are
    // put in row-major order and shuffled, and the guests take them in turn, so no two guests share a path tile until
    // there are more guests than tiles. Empty when there are no candidates.
    std::vector<CrowdSpot> PlanStartingCrowd(
        std::span<const TileCoordsXYZ> candidates, uint32_t count, const std::array<uint32_t, 2>& seed);
} // namespace OpenRCT2::Zoo::Layout
