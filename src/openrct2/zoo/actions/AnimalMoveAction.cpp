/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalMoveAction.h"

#include "../../GameState.h"
#include "../../core/DataSerialiser.h"
#include "../../entity/EntityRegistry.h"
#include "../../localisation/StringIds.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../enclosure/EnclosureMapView.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/Animal.h"
#include "AnimalDropChecks.h"

namespace OpenRCT2::Zoo
{
    using GameActions::Result;
    using GameActions::Status;

    namespace
    {
        Result Error(Status status, StringId message)
        {
            return Result(status, STR_ZOO_CANT_MOVE_ANIMAL, message);
        }

        StringId BlockMessage(Animal::PickupBlock block)
        {
            return block == Animal::PickupBlock::encounter ? STR_ZOO_MOVE_BLOCKED_ENCOUNTER : STR_ZOO_MOVE_BLOCKED_CARE;
        }
    } // namespace

    AnimalMoveAction::AnimalMoveAction(AnimalMoveStep step, EntityId animalId, const CoordsXY& loc)
        : _step(step)
        , _animalId(animalId)
        , _loc(loc)
    {
    }

    void AnimalMoveAction::AcceptParameters(GameActions::GameActionParameterVisitor& visitor)
    {
        visitor.Visit("id", _animalId);
        visitor.Visit(_loc);
        visitor.Visit("step", _step);
    }

    uint16_t AnimalMoveAction::GetActionFlags() const
    {
        return GameAction::GetActionFlags() | GameActions::Flags::AllowWhilePaused;
    }

    void AnimalMoveAction::Serialise(DataSerialiser& stream)
    {
        GameAction::Serialise(stream);
        stream << DS_TAG(_step) << DS_TAG(_animalId) << DS_TAG(_loc);
    }

    Result AnimalMoveAction::Query(GameState_t& gameState, Park::ParkData&) const
    {
        if (_step > AnimalMoveStep::cancel)
            return Error(Status::invalidParameters, kStringIdNone);
        const auto* animal = gameState.entities.tryGetEntity<Animal>(_animalId);
        if (animal == nullptr)
            return Error(Status::invalidParameters, STR_ZOO_ANIMAL_NOT_FOUND);

        Result result;
        result.position = animal->getLocation();
        switch (_step)
        {
            case AnimalMoveStep::pickUp:
                if (animal->isHeld())
                    return Error(Status::disallowed, STR_ZOO_ANIMAL_ALREADY_HELD);
                if (const auto block = animal->pickupBlock(); block != Animal::PickupBlock::none)
                    return Error(Status::disallowed, BlockMessage(block));
                return result;
            case AnimalMoveStep::cancel:
                return result;
            case AnimalMoveStep::place:
                break;
        }

        if (!animal->isHeld())
            return Error(Status::disallowed, STR_ZOO_ANIMAL_NOT_HELD);
        if (const auto site = CheckDropSite(gameState, _loc); !site.ok())
            return Error(site.status, site.message);
        const TileCoordsXY tile{ _loc };
        if (const auto drop = CheckDropEnclosure(gameState, tile, animal->speciesIndex); !drop.ok())
            return Error(drop.status, drop.message);
        const auto centre = tile.toCoordsXY().toTileCentre();
        result.position = { centre, WalkingZ(centre) };
        return result;
    }

    Result AnimalMoveAction::Execute(GameState_t& gameState, Park::ParkData& park) const
    {
        auto result = Query(gameState, park);
        if (result.error != Status::ok)
            return result;

        auto* animal = gameState.entities.tryGetEntity<Animal>(_animalId);
        auto& holds = GetZooState(gameState).animalHolds;
        switch (_step)
        {
            case AnimalMoveStep::pickUp:
                animal->pickUp();
                holds.push_back({ GetPlayer(), _animalId });
                break;
            case AnimalMoveStep::cancel:
                animal->putBack();
                std::erase_if(holds, [&](const AnimalHold& hold) { return hold.animal == _animalId; });
                break;
            case AnimalMoveStep::place:
            {
                const EnclosureMapView map;
                const auto home = GetZooState(gameState).enclosures.createForRegion(map, TileCoordsXY{ _loc });
                if (!home.has_value())
                    return Error(Status::disallowed, STR_ZOO_AREA_NOT_ENCLOSED);
                animal->dropAt(result.position, *home);
                animal->addStress(kAnimalMoveStress);
                std::erase_if(holds, [&](const AnimalHold& hold) { return hold.animal == _animalId; });
                break;
            }
        }
        return result;
    }
} // namespace OpenRCT2::Zoo
