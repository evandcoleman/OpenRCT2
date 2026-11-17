/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalRemoveAction.h"

#include "../../GameState.h"
#include "../../core/DataSerialiser.h"
#include "../../entity/EntityRegistry.h"
#include "../../localisation/StringIds.h"
#include "../entity/Animal.h"

namespace OpenRCT2::Zoo
{
    using GameActions::Result;
    using GameActions::Status;

    AnimalRemoveAction::AnimalRemoveAction(EntityId animalId)
        : _animalId(animalId)
    {
    }

    void AnimalRemoveAction::AcceptParameters(GameActions::GameActionParameterVisitor& visitor)
    {
        visitor.Visit("id", _animalId);
    }

    void AnimalRemoveAction::Serialise(DataSerialiser& stream)
    {
        GameAction::Serialise(stream);
        stream << DS_TAG(_animalId);
    }

    Result AnimalRemoveAction::Query(GameState_t& gameState, Park::ParkData&) const
    {
        const auto* animal = gameState.entities.tryGetEntity<Animal>(_animalId);
        if (animal == nullptr)
            return Result(Status::invalidParameters, STR_ZOO_CANT_REMOVE_ANIMAL, STR_ZOO_ANIMAL_NOT_FOUND);
        Result result;
        result.position = animal->getLocation();
        return result;
    }

    Result AnimalRemoveAction::Execute(GameState_t& gameState, Park::ParkData& park) const
    {
        auto result = Query(gameState, park);
        if (result.error != Status::ok)
            return result;
        gameState.entities.tryGetEntity<Animal>(_animalId)->remove(gameState);
        return result;
    }
} // namespace OpenRCT2::Zoo
