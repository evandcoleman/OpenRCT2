/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumTankRemoveAction.h"

#include "../../GameState.h"
#include "../../core/DataSerialiser.h"
#include "../../localisation/StringIds.h"
#include "../../ride/Ride.h"
#include "../ZooState.h"
#include "../aquarium/AquariumRide.h"

namespace OpenRCT2::Zoo
{
    using GameActions::Result;
    using GameActions::Status;

    AquariumTankRemoveAction::AquariumTankRemoveAction(RideId ride, uint8_t tank)
        : _ride(ride)
        , _tank(tank)
    {
    }

    void AquariumTankRemoveAction::AcceptParameters(GameActions::GameActionParameterVisitor& visitor)
    {
        visitor.Visit("ride", _ride);
        visitor.Visit("tank", _tank);
    }

    void AquariumTankRemoveAction::Serialise(DataSerialiser& stream)
    {
        GameAction::Serialise(stream);
        stream << DS_TAG(_ride) << DS_TAG(_tank);
    }

    uint16_t AquariumTankRemoveAction::GetActionFlags() const
    {
        return GameAction::GetActionFlags() | GameActions::Flags::AllowWhilePaused;
    }

    Result AquariumTankRemoveAction::Query(GameState_t& gameState, Park::ParkData&) const
    {
        const auto* ride = GetAquarium(_ride);
        if (ride == nullptr)
            return Result(Status::invalidParameters, STR_ZOO_CANT_REMOVE_TANK, STR_ZOO_NOT_AN_AQUARIUM);
        const auto* record = GetZooState(gameState).aquariums.find(_ride);
        if (record == nullptr || _tank >= record->tanks.size())
            return Result(Status::invalidParameters, STR_ZOO_CANT_REMOVE_TANK, STR_ZOO_NO_SUCH_TANK);
        Result result;
        result.position = ride->getStation().getStart();
        return result;
    }

    Result AquariumTankRemoveAction::Execute(GameState_t& gameState, Park::ParkData& park) const
    {
        auto result = Query(gameState, park);
        if (result.error != Status::ok)
            return result;
        auto& zoo = GetZooState(gameState);
        zoo.aquariums = WithTankRemoved(std::move(zoo.aquariums), _ride, _tank);
        return result;
    }
} // namespace OpenRCT2::Zoo
