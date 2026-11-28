/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "AquariumState.h"

#include <cstdint>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    /**
     * Refuses aquarium records a load found (M24, D-3417): more records than rides, records not sorted by ride id with no
     * repeats, an unknown tank kind, more than kMaxTanksPerAquarium tanks, stock rows not sorted by species with no
     * repeats, or a row of 0. Throws std::runtime_error. `schemaVersion` is the zoo chunk's: before schema 13 a tank is a
     * tank kind (M26, D-3734); after it, any display kind (the theme check follows in SanitiseAquariumState).
     */
    void ValidateAquariumState(const AquariumState& state, uint32_t schemaVersion);

    /**
     * Brings loaded records back in line with the park: a record whose ride is gone or is no longer an aquarium is
     * dropped, stock rows naming anything but a loaded tank species are dropped, and a service keeper that is not a
     * zookeeper in PeepState::servicingTanks is released. A display of a kind its house's theme does not hold is dropped with its stock and a warning (M26, D-3734),
     * then a tank stocked past its capacity is refused (std::runtime_error).
     */
    [[nodiscard]] AquariumState SanitiseAquariumState(
        AquariumState state, GameState_t& gameState, const TankSpeciesLookup& lookup);
} // namespace OpenRCT2::Zoo
