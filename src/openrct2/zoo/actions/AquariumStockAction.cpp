/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumStockAction.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../core/DataSerialiser.h"
#include "../../localisation/StringIds.h"
#include "../../management/Finance.h"
#include "../../object/ObjectManager.h"
#include "../../ride/Ride.h"
#include "../ZooState.h"
#include "../aquarium/AquariumRide.h"
#include "../object/AnimalObject.h"
#include "../research/AnimalResearch.h"

namespace OpenRCT2::Zoo
{
    using GameActions::Result;
    using GameActions::Status;

    AquariumStockAction::AquariumStockAction(RideId ride, uint8_t tank, ObjectEntryIndex species, int16_t delta)
        : _ride(ride)
        , _tank(tank)
        , _species(species)
        , _delta(delta)
    {
    }

    void AquariumStockAction::AcceptParameters(GameActions::GameActionParameterVisitor& visitor)
    {
        visitor.Visit("ride", _ride);
        visitor.Visit("tank", _tank);
        visitor.Visit("species", _species);
        visitor.Visit("delta", _delta);
    }

    void AquariumStockAction::Serialise(DataSerialiser& stream)
    {
        GameAction::Serialise(stream);
        stream << DS_TAG(_ride) << DS_TAG(_tank) << DS_TAG(_species) << DS_TAG(_delta);
    }

    uint16_t AquariumStockAction::GetActionFlags() const
    {
        return GameAction::GetActionFlags() | GameActions::Flags::AllowWhilePaused;
    }

    Result AquariumStockAction::Query(GameState_t& gameState, Park::ParkData&) const
    {
        const auto refuse = [](Status status, StringId message) {
            return Result(status, STR_ZOO_CANT_CHANGE_TANK_STOCK, message);
        };
        const auto* ride = GetAquarium(_ride);
        if (ride == nullptr)
            return refuse(Status::invalidParameters, STR_ZOO_NOT_AN_AQUARIUM);
        const auto* record = GetZooState(gameState).aquariums.find(_ride);
        if (record == nullptr || _tank >= record->tanks.size())
            return refuse(Status::invalidParameters, STR_ZOO_NO_SUCH_TANK);
        if (_delta == 0)
            return refuse(Status::invalidParameters, kStringIdNone);
        auto& objects = GetContext()->GetObjectManager();
        const auto* species = objects.GetLoadedObject<AnimalObject>(_species);
        if (species == nullptr || !species->getSpecies().aquarium.has_value())
            return refuse(Status::invalidParameters, STR_ZOO_NOT_A_TANK_SPECIES);

        const auto& tank = record->tanks[_tank];
        const auto here = CountOf(tank, _species);
        Result result;
        result.position = ride->getStation().getStart();
        if (_delta < 0)
        {
            if (here < -static_cast<int32_t>(_delta))
                return refuse(Status::disallowed, STR_ZOO_NOT_ENOUGH_IN_TANK);
            return result;
        }
        if (!IsSpeciesAvailable(gameState, _species))
            return refuse(Status::disallowed, STR_ZOO_SPECIES_NOT_RESEARCHED);
        const auto lookup = TankSpeciesFrom([&objects](ObjectEntryIndex index) {
            return objects.GetLoadedObject<AnimalObject>(index);
        });
        const auto refusal = CanStock(
            tank.kind, TankLoad(tank, lookup), here, *species->getSpecies().aquarium, static_cast<uint32_t>(_delta));
        if (refusal != StockRefusal::none)
            return refuse(Status::disallowed, StockRefusalMessage(refusal));
        result.expenditure = ExpenditureType::animalTrade;
        result.cost = species->getSpecies().price * _delta;
        return result;
    }

    Result AquariumStockAction::Execute(GameState_t& gameState, Park::ParkData& park) const
    {
        auto result = Query(gameState, park);
        if (result.error != Status::ok)
            return result;
        auto& zoo = GetZooState(gameState);
        zoo.aquariums = WithStockChanged(std::move(zoo.aquariums), _ride, _tank, _species, _delta);
        return result;
    }
} // namespace OpenRCT2::Zoo
