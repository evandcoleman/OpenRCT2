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
#include "../enclosure/EnclosureMapView.h"
#include "../enclosure/PlacementCheck.h"
#include "../entity/Animal.h"
#include "../object/AnimalObject.h"
#include "../lifecycle/AnimalLifecycle.h"
#include "../research/AnimalResearch.h"

namespace OpenRCT2::Zoo
{
    using GameActions::Result;
    using GameActions::Status;

    namespace
    {
        Result Error(Status status, StringId message)
        {
            return Result(status, STR_ZOO_CANT_PLACE_ANIMAL, message);
        }
    } // namespace

    AnimalPlaceAction::AnimalPlaceAction(const CoordsXY& loc, ObjectEntryIndex species, uint8_t sex)
        : _loc(loc)
        , _species(species)
        , _sex(sex)
    {
    }

    void AnimalPlaceAction::AcceptParameters(GameActions::GameActionParameterVisitor& visitor)
    {
        visitor.Visit(_loc);
        visitor.Visit("species", _species);
        visitor.VisitOptional("sex", _sex); // plugins may leave it out: kAutoSex
    }

    void AnimalPlaceAction::Serialise(DataSerialiser& stream)
    {
        GameAction::Serialise(stream);
        stream << DS_TAG(_loc) << DS_TAG(_species) << DS_TAG(_sex);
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
        if (_sex != kAutoSex && _sex >= static_cast<uint8_t>(AnimalSex::count))
            return Error(Status::invalidParameters, kStringIdNone);

        const TileCoordsXY tile{ _loc };
        const auto centre = tile.toCoordsXY().toTileCentre();
        if (!MapIsLocationInPark(centre) && !gameState.cheats.sandboxMode)
            return Error(Status::notOwned, STR_LAND_NOT_OWNED_BY_PARK);

        const auto* species = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(_species);
        if (species == nullptr)
            return Error(Status::invalidParameters, STR_ZOO_SPECIES_NOT_AVAILABLE);
        if (!IsSpeciesAvailable(gameState, _species))
            return Error(Status::disallowed, STR_ZOO_SPECIES_NOT_RESEARCHED);

        if (gameState.entities.getNumFreeEntities() < kMinFreeEntitiesForAnimal
            || gameState.entities.getEntityListCount(EntityType::animal) >= kMaxAnimalsInPark)
            return Error(Status::noFreeElements, STR_ZOO_TOO_MANY_ANIMALS);

        // Always re-detect: the registry may be stale until the next zoo tick recomputes it.
        const EnclosureMapView map;
        const auto lookup = [](ObjectEntryIndex index) {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        };
        const auto placement = CheckAnimalPlacement(
            map, tile, {}, SpeciesPlacementAt(GetZooState(gameState), tile, _species, lookup));
        if (!placement.enclosed)
            return Error(Status::disallowed, placement.error);
        // A pylon of overhead track stands here, or may (D-2815, M19): an animal is not put on it.
        if (map.contents(tile).onFooting)
            return Error(Status::disallowed, STR_ZOO_ON_FOOTING);

        Result result;
        result.expenditure = ExpenditureType::animalTrade; // D-1908
        result.cost = species->getSpecies().price;
        result.position = { centre, WalkingZ(centre) };
        if (!execute)
            return result;

        const auto enclosure = GetZooState(gameState).enclosures.createForRegion(map, tile);
        if (!enclosure.has_value())
            return Error(Status::disallowed, STR_ZOO_AREA_NOT_ENCLOSED);
        const auto sex = _sex == kAutoSex ? SexForNewcomer(*enclosure, _species) : static_cast<AnimalSex>(_sex);
        auto* animal = Animal::create(gameState, result.position, _species, *enclosure);
        if (animal == nullptr)
            return Error(Status::noFreeElements, STR_ZOO_TOO_MANY_ANIMALS);
        GiveYoungAdultLifecycle(*animal, species->getSpecies().lifecycle, sex);

        result.setData(AnimalPlaceActionResult{ animal->id });
        return result;
    }
} // namespace OpenRCT2::Zoo
