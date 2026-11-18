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

#include <cstdint>
#include <tuple>

namespace OpenRCT2::Zoo
{
    /**
     * Finite water (M11, D-2105). A trough holds this many drinks when full; flooded tiles never run dry. A module
     * constant, not an object property, so other park types need not carry it.
     */
    constexpr uint16_t kTroughCapacityDrinks = 8;

    // One trough's water, keyed by its tile and the base z of its scenery element (saved in schema 8).
    struct TroughLevel
    {
        TileCoordsXY tile;
        int32_t baseZ{};
        uint16_t level{ kTroughCapacityDrinks };

        [[nodiscard]] auto key() const
        {
            return std::tuple{ tile.x, tile.y, baseZ };
        }
        bool operator==(const TroughLevel&) const = default;
    };

    // Troughs are kept sorted by (x, y, z); the save refuses any other order.
    [[nodiscard]] inline bool TroughBefore(const TroughLevel& a, const TroughLevel& b)
    {
        return a.key() < b.key();
    }

} // namespace OpenRCT2::Zoo
