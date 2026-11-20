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

namespace OpenRCT2::Zoo
{
    /**
     * Removes one tank from an aquarium (M24, D-3404). Its animals go with it, as a sale for nothing; the tanks after it
     * move up one place. Nothing is refunded.
     */
    class AquariumTankRemoveAction final : public GameActions::GameActionBase<GameCommand::removeAquariumTank>
    {
    private:
        RideId _ride{ RideId::GetNull() };
        uint8_t _tank{};

    public:
        AquariumTankRemoveAction() = default;
        AquariumTankRemoveAction(RideId ride, uint8_t tank);

        void AcceptParameters(GameActions::GameActionParameterVisitor& visitor) final;
        uint16_t GetActionFlags() const override;
        void Serialise(DataSerialiser& stream) override;
        GameActions::Result Query(GameState_t& gameState, Park::ParkData& park) const override;
        GameActions::Result Execute(GameState_t& gameState, Park::ParkData& park) const override;
    };
} // namespace OpenRCT2::Zoo
