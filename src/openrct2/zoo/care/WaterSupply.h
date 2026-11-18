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
#include <span>
#include <tuple>
#include <vector>

namespace OpenRCT2::Zoo
{
    struct DrinkPoint;

    /**
     * Finite water (M11, D-2105). A trough holds this many drinks when full; flooded tiles never run dry. A module
     * constant, not an object property, so other park types need not carry it. Four drinks: the m1 pen's three
     * capybaras drink three times in their first 30 days, so an unkept trough runs dry on days 32-36 (D-2116).
     */
    constexpr uint16_t kTroughCapacityDrinks = 4;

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

    // The level of the trough at (tile, baseZ) in a sorted list; a trough with no record is full.
    [[nodiscard]] uint16_t TroughLevelAt(std::span<const TroughLevel> levels, const TileCoordsXY& tile, int32_t baseZ);

    /**
     * After a recompute: the troughs now in pens (`present`, any order, levels ignored) keep their old level, new ones
     * start full and troughs no longer in a pen are dropped. Sorted by (x, y, z), each trough once.
     */
    [[nodiscard]] std::vector<TroughLevel> ReconcileTroughLevels(
        std::span<const TroughLevel> levels, std::span<const TroughLevel> present);

    /**
     * The park's trough water as animals drink it and keepers refill it, over ZooState::troughLevels. Remembers
     * whether any trough went dry or came back from dry, since the habitats (drink points, the water score) then
     * need a rescan.
     */
    class TroughWater
    {
    public:
        explicit TroughWater(std::vector<TroughLevel>& levels)
            : _levels(levels)
        {
        }

        // One drink at `point`: a flooded tile always has water; a trough gives one drink, none when it is dry.
        bool drink(const DrinkPoint& point);
        // Fills a known trough to the brim. False when it has no record (not in a pen).
        bool refill(const TileCoordsXY& tile, int32_t baseZ);
        [[nodiscard]] uint16_t level(const TileCoordsXY& tile, int32_t baseZ) const;
        [[nodiscard]] bool wetnessChanged() const
        {
            return _wetnessChanged;
        }

    private:
        TroughLevel* find(const TileCoordsXY& tile, int32_t baseZ);

        std::vector<TroughLevel>& _levels;
        bool _wetnessChanged{};
    };
} // namespace OpenRCT2::Zoo
