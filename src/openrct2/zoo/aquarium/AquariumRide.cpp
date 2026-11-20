/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumRide.h"

#include "../../localisation/StringIds.h"
#include "../../ride/Ride.h"

#include <utility>

namespace OpenRCT2::Zoo
{
    Ride* GetAquarium(RideId ride)
    {
        auto* found = GetRide(ride);
        return found != nullptr && found->type == RIDE_TYPE_AQUARIUM ? found : nullptr;
    }

    TankSpeciesLookup TankSpeciesFrom(SpeciesLookup species)
    {
        return [species = std::move(species)](ObjectEntryIndex index) -> const TankSpeciesTraits* {
            const auto* object = species ? species(index) : nullptr;
            if (object == nullptr || !object->getSpecies().aquarium.has_value())
                return nullptr;
            return &*object->getSpecies().aquarium;
        };
    }

    StringId StockRefusalMessage(StockRefusal refusal)
    {
        switch (refusal)
        {
            case StockRefusal::none:
                return kStringIdNone;
            case StockRefusal::wrongKind:
                return STR_ZOO_WRONG_TANK_KIND;
            case StockRefusal::wrongTemperature:
                return STR_ZOO_WRONG_WATER_TEMPERATURE;
            case StockRefusal::tankFull:
                return STR_ZOO_TANK_FULL;
            case StockRefusal::tooManyOfSpecies:
                return STR_ZOO_TOO_MANY_OF_SPECIES;
        }
        return kStringIdNone;
    }
} // namespace OpenRCT2::Zoo
