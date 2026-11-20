/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../Identifiers.h"
#include "../../localisation/StringIdType.h"
#include "../object/AnimalObject.h"
#include "AquariumRules.h"
#include "AquariumState.h"

namespace OpenRCT2
{
    struct Ride;
}

namespace OpenRCT2::Zoo
{
    // The aquarium with this id (M24, D-3402); null when no ride has the id or the ride is of another type.
    [[nodiscard]] Ride* GetAquarium(RideId ride);
    // Tank species traits from the animal objects `species` finds; null for a land species or an unloaded index.
    [[nodiscard]] TankSpeciesLookup TankSpeciesFrom(SpeciesLookup species);
    // The message a stocking refusal shows (kStringIdNone for none).
    [[nodiscard]] StringId StockRefusalMessage(StockRefusal refusal);
} // namespace OpenRCT2::Zoo
