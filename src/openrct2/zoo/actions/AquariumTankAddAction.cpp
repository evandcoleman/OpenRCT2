/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumTankAddAction.h"

#include "../../GameState.h"
#include "../../core/DataSerialiser.h"
#include "../../localisation/StringIds.h"
#include "../../management/Finance.h"
#include "../../ride/Ride.h"
#include "../ZooState.h"
#include "../aquarium/AquariumRide.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    using GameActions::Result;
    using GameActions::Status;

    AquariumTankAddAction::AquariumTankAddAction(RideId ride, DisplayKind kind)
        : _ride(ride)
        , _kind(kind)
    {
    }

    void AquariumTankAddAction::AcceptParameters(GameActions::GameActionParameterVisitor& visitor)
    {
        visitor.Visit("ride", _ride);
        visitor.Visit("kind", _kind);
    }

    void AquariumTankAddAction::Serialise(DataSerialiser& stream)
    {
        GameAction::Serialise(stream);
        stream << DS_TAG(_ride) << DS_TAG(_kind);
    }

    uint16_t AquariumTankAddAction::GetActionFlags() const
    {
        return GameAction::GetActionFlags() | GameActions::Flags::AllowWhilePaused;
    }

    Result AquariumTankAddAction::Query(GameState_t& gameState, Park::ParkData&) const
    {
        const auto* ride = GetAquarium(_ride);
        if (ride == nullptr)
            return Result(Status::invalidParameters, STR_ZOO_CANT_ADD_TANK, STR_ZOO_NOT_AN_AQUARIUM);
        if (_kind >= DisplayKind::count)
            return Result(Status::invalidParameters, STR_ZOO_CANT_ADD_TANK, kStringIdNone);
        // M26 (D-3732): a house holds only its theme's kinds.
        const auto held = HouseDisplayKinds(*ride);
        if (std::ranges::find(held, _kind) == held.end())
            return Result(Status::disallowed, STR_ZOO_CANT_ADD_TANK, STR_ZOO_DISPLAY_NOT_FOR_HOUSE);
        const auto* record = GetZooState(gameState).aquariums.find(_ride);
        if (record != nullptr && record->tanks.size() >= kMaxTanksPerAquarium)
            return Result(Status::disallowed, STR_ZOO_CANT_ADD_TANK, STR_ZOO_AQUARIUM_NO_ROOM);
        Result result;
        result.expenditure = ExpenditureType::rideConstruction;
        result.cost = GetTankSpec(_kind).cost;
        result.position = ride->getStation().getStart();
        return result;
    }

    Result AquariumTankAddAction::Execute(GameState_t& gameState, Park::ParkData& park) const
    {
        auto result = Query(gameState, park);
        if (result.error != Status::ok)
            return result;
        auto& zoo = GetZooState(gameState);
        zoo.aquariums = WithTankAdded(std::move(zoo.aquariums), _ride, _kind);
        return result;
    }
} // namespace OpenRCT2::Zoo
