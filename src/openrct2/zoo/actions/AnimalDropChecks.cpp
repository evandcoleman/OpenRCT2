/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalDropChecks.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../localisation/StringIds.h"
#include "../../object/ObjectManager.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../enclosure/EnclosureMapView.h"
#include "../enclosure/PlacementCheck.h"
#include "../object/AnimalObject.h"

namespace OpenRCT2::Zoo
{
    using GameActions::Status;

    DropVerdict CheckDropSite(const GameState_t& gameState, const CoordsXY& loc)
    {
        if (!MapIsLocationValid(loc))
            return { Status::invalidParameters, STR_OFF_EDGE_OF_MAP };
        const auto centre = TileCoordsXY{ loc }.toCoordsXY().toTileCentre();
        if (!MapIsLocationInPark(centre) && !gameState.cheats.sandboxMode)
            return { Status::notOwned, STR_LAND_NOT_OWNED_BY_PARK };
        return {};
    }

    DropVerdict CheckDropEnclosure(GameState_t& gameState, const TileCoordsXY& tile, ObjectEntryIndex species)
    {
        const EnclosureMapView map;
        const auto lookup = [](ObjectEntryIndex index) {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        };
        const auto placement = CheckAnimalPlacement(
            map, tile, {}, SpeciesPlacementAt(GetZooState(gameState), tile, species, lookup));
        if (!placement.enclosed)
            return { Status::disallowed, placement.error };
        // A pylon of overhead track stands here, or may (D-2815, M19): an animal is not put on it.
        if (map.contents(tile).onFooting)
            return { Status::disallowed, STR_ZOO_ON_FOOTING };
        return {};
    }
} // namespace OpenRCT2::Zoo
