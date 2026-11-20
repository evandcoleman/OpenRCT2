/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../object/AnimalObject.h"
#include "AquariumState.h"

#include <optional>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    // An escape artist that broke out of its den at a day start (D-3408).
    struct AquariumEscape
    {
        RideId ride{ RideId::GetNull() };
        ObjectEntryIndex species{ kObjectEntryIndexNull };

        bool operator==(const AquariumEscape&) const = default;
    };

    struct AquariumDayResult
    {
        AquariumState state;
        std::vector<AquariumEscape> escapes;
    };

    /**
     * One day for every aquarium (M24, D-3407, D-3408), in ride-id order and tank order, with no RNG: water falls by
     * DailyWaterDecay of the tank's load, food by DailyFoodDecay, an octopus den's security by kDenSecurityDecayPerDay,
     * and then a den whose security is 0 loses one escape artist (the lowest species index first). Records totals.
     */
    [[nodiscard]] AquariumDayResult AdvanceAquariumDay(AquariumState state, const TankSpeciesLookup& lookup);

    // The welfare of a tank's stock (D-3407): the mean, over its stocked species, of ComputeWelfare(TankNeeds). nullopt
    // for a tank with nothing in it.
    [[nodiscard]] std::optional<uint8_t> TankWelfare(const AquariumTank& tank, const TankSpeciesLookup& lookup);

    // The day pass on the park: AdvanceAquariumDay, then a news item and a care-total count for each escape.
    void RunAquariumDay(GameState_t& gameState, const SpeciesLookup& species);
} // namespace OpenRCT2::Zoo
