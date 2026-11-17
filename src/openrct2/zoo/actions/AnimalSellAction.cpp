/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalSellAction.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../core/DataSerialiser.h"
#include "../../entity/EntityRegistry.h"
#include "../../localisation/StringIds.h"
#include "../../management/Finance.h"
#include "../../object/ObjectManager.h"
#include "../ZooState.h"
#include "../entity/Animal.h"
#include "../lifecycle/Lifecycle.h"
#include "../object/AnimalObject.h"

namespace OpenRCT2::Zoo
{
    using GameActions::Result;
    using GameActions::Status;

    AnimalSellAction::AnimalSellAction(EntityId animalId)
        : _animalId(animalId)
    {
    }

    void AnimalSellAction::AcceptParameters(GameActions::GameActionParameterVisitor& visitor)
    {
        visitor.Visit("id", _animalId);
    }

    void AnimalSellAction::Serialise(DataSerialiser& stream)
    {
        GameAction::Serialise(stream);
        stream << DS_TAG(_animalId);
    }

    Result AnimalSellAction::Query(GameState_t& gameState, Park::ParkData&) const
    {
        const auto* animal = gameState.entities.tryGetEntity<Animal>(_animalId);
        if (animal == nullptr)
            return Result(Status::invalidParameters, STR_ZOO_CANT_SELL_ANIMAL, STR_ZOO_ANIMAL_NOT_FOUND);
        // A species that is not loaded has no price: the animal still leaves, for nothing.
        const auto* species = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal->speciesIndex);
        Result result;
        result.expenditure = ExpenditureType::animalTrade;
        result.cost = species == nullptr
            ? 0
            : -SaleValue(species->getSpecies().price, animal->lifeStage(species), animal->welfare);
        result.position = animal->getLocation();
        return result;
    }

    Result AnimalSellAction::Execute(GameState_t& gameState, Park::ParkData& park) const
    {
        auto result = Query(gameState, park);
        if (result.error != Status::ok)
            return result;
        gameState.entities.tryGetEntity<Animal>(_animalId)->remove(gameState);
        GetZooState(gameState).lifecycleTotals.sales++;
        return result;
    }
} // namespace OpenRCT2::Zoo
