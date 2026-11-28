/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../Identifiers.h"
#include "../../actions/GameAction.hpp"
#include "../aquarium/TankKind.h"

namespace OpenRCT2::Zoo
{
    /**
     * Adds a tank of one kind to an aquarium (M24, D-3404): full of water and food, empty of animals, at the end of its
     * list. Costs the kind's price, booked to ExpenditureType::rideConstruction. Refused on anything but an aquarium and
     * on an aquarium that already has kMaxTanksPerAquarium tanks.
     */
    class AquariumTankAddAction final : public GameActions::GameActionBase<GameCommand::addAquariumTank>
    {
    private:
        RideId _ride{ RideId::GetNull() };
        DisplayKind _kind{ DisplayKind::reef };

    public:
        AquariumTankAddAction() = default;
        AquariumTankAddAction(RideId ride, DisplayKind kind);

        void AcceptParameters(GameActions::GameActionParameterVisitor& visitor) final;
        uint16_t GetActionFlags() const override;
        void Serialise(DataSerialiser& stream) override;
        GameActions::Result Query(GameState_t& gameState, Park::ParkData& park) const override;
        GameActions::Result Execute(GameState_t& gameState, Park::ParkData& park) const override;
    };
} // namespace OpenRCT2::Zoo
