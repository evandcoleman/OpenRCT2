/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../localisation/StringIdType.h"
#include "../object/AnimalObject.h"
#include "EnclosureDetector.h"

#include <functional>
#include <vector>

namespace OpenRCT2::Zoo
{
    struct ZooState;

    // Whether an animal can be put on a tile, as far as its enclosure is concerned.
    struct PlacementCheck
    {
        bool enclosed{};
        StringId error{ kStringIdNone };   // why not, when !enclosed
        StringId warning{ kStringIdNone }; // allowed, but the player should know (M5: incompatible species)
        std::vector<TileCoordsXY> tiles;  // the enclosed region, row-major; empty unless enclosed
    };

    // The species being placed and the species already living in the region (M5).
    struct PlacementSpecies
    {
        const HabitatPreferences* species{}; // null: no species checks
        std::vector<const HabitatPreferences*> residents;
        bool canSwim{}; // M26 (D-3738): a water moat does not hold it
    };

    /**
     * Detects the region around `tile` and picks the message a player sees when it is not
     * an enclosure, or a warning when the species won't get on with a resident (D-14xx).
     * Used by AnimalPlaceAction and by the placement tool's highlight.
     */
    PlacementCheck CheckAnimalPlacement(
        const IEnclosureMapView& map, const TileCoordsXY& tile, const DetectorOptions& options = {},
        const PlacementSpecies& species = {});

    /**
     * `species` and the species of the animals already housed in the enclosure that holds `tile`
     * (none when the tile is in no enclosure yet). Species `lookup` can't find are left out.
     */
    PlacementSpecies SpeciesPlacementAt(
        const ZooState& zoo, const TileCoordsXY& tile, ObjectEntryIndex species, const SpeciesLookup& lookup);

    /**
     * The species the animal placement window lists, in index order, from the first `count` entries: loaded, available
     * (`isAvailable`: researched, D-1705) and living on the map. Tank species are left out: they live only in an
     * aquarium's tanks and the map refuses them (M24, D-3423).
     */
    [[nodiscard]] std::vector<ObjectEntryIndex> MapPlacementSpecies(
        size_t count, const SpeciesLookup& lookup, const std::function<bool(ObjectEntryIndex)>& isAvailable);
} // namespace OpenRCT2::Zoo
