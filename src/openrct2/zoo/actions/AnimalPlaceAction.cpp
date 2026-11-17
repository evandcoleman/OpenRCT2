/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalPlaceAction.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../core/DataSerialiser.h"
#include "../../entity/EntityRegistry.h"
#include "../../localisation/StringIds.h"
#include "../../object/ObjectManager.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureMapView.h"
#include "../entity/Animal.h"
#include "../object/AnimalObject.h"

namespace OpenRCT2::Zoo
{
    using GameActions::Result;
    using GameActions::Status;

    namespace
    {
        // The detector stops at the first problem its fill meets, so an open field next to a
        // path reports pathInside. The message is chosen from the clicked tile instead.
        StringId NotEnclosedMessage(const IEnclosureMapView& map, const TileCoordsXY& tile, RegionReason reason)
        {
            const auto contents = map.contents(tile);
            if (contents.lowestPathZ.has_value() || contents.hasTrack || contents.hasEntrance)
                return STR_ZOO_ENCLOSURE_HAS_PATH;
            if (reason == RegionReason::tooLarge)
                return STR_ZOO_ENCLOSURE_TOO_LARGE;
            return STR_ZOO_AREA_NOT_ENCLOSED;
        }

        Result Error(Status status, StringId message)
        {
            return Result(status, STR_ZOO_CANT_PLACE_ANIMAL, message);
        }
    } // namespace

    AnimalPlaceAction::AnimalPlaceAction(const CoordsXY& loc, ObjectEntryIndex species)
        : _loc(loc)
        , _species(species)
    {
    }

    void AnimalPlaceAction::AcceptParameters(GameActions::GameActionParameterVisitor& visitor)
    {
        visitor.Visit(_loc);
        visitor.Visit("species", _species);
    }

    void AnimalPlaceAction::Serialise(DataSerialiser& stream)
    {
        GameAction::Serialise(stream);
        stream << DS_TAG(_loc) << DS_TAG(_species);
    }

    Result AnimalPlaceAction::Query(GameState_t& gameState, Park::ParkData&) const
    {
        return QueryExecute(gameState, false);
    }

    Result AnimalPlaceAction::Execute(GameState_t& gameState, Park::ParkData&) const
    {
        return QueryExecute(gameState, true);
    }

    Result AnimalPlaceAction::QueryExecute(GameState_t& gameState, bool execute) const
    {
        if (!MapIsLocationValid(_loc))
            return Error(Status::invalidParameters, STR_OFF_EDGE_OF_MAP);

        const TileCoordsXY tile{ _loc };
        const auto centre = tile.toCoordsXY().toTileCentre();
        if (!MapIsLocationInPark(centre) && !gameState.cheats.sandboxMode)
            return Error(Status::notOwned, STR_LAND_NOT_OWNED_BY_PARK);

        const auto* species = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(_species);
        if (species == nullptr)
            return Error(Status::invalidParameters, STR_ZOO_SPECIES_NOT_AVAILABLE);

        if (gameState.entities.getNumFreeEntities() < kMinFreeEntitiesForAnimal
            || gameState.entities.getEntityListCount(EntityType::animal) >= kMaxAnimalsInPark)
            return Error(Status::noFreeElements, STR_ZOO_TOO_MANY_ANIMALS);

        // Always re-detect: the registry may be stale until the next zoo tick recomputes it.
        const EnclosureMapView map;
        const auto region = DetectRegion(map, tile);
        if (!region.enclosed)
            return Error(Status::disallowed, NotEnclosedMessage(map, tile, region.reason));

        Result result;
        result.expenditure = ExpenditureType::landscaping;
        result.cost = species->getSpecies().price;
        result.position = { centre, TileElementHeight(centre) };
        if (!execute)
            return result;

        const auto enclosure = GetZooState(gameState).enclosures.createForRegion(map, tile);
        if (!enclosure.has_value())
            return Error(Status::disallowed, STR_ZOO_AREA_NOT_ENCLOSED);
        auto* animal = Animal::create(gameState, result.position, _species, *enclosure);
        if (animal == nullptr)
            return Error(Status::noFreeElements, STR_ZOO_TOO_MANY_ANIMALS);

        result.setData(AnimalPlaceActionResult{ animal->id });
        return result;
    }
} // namespace OpenRCT2::Zoo
