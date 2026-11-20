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
#include "../../object/ObjectTypes.h"

namespace OpenRCT2::Zoo
{
    /**
     * Puts animals of one tank species into a tank, or takes them out (M24, D-3405, D-3406). A positive delta buys them at
     * the species price, booked to ExpenditureType::animalTrade, and is refused when the species is not researched or
     * the tank rules (CanStock) refuse it; a negative delta takes them out for nothing.
     */
    class AquariumStockAction final : public GameActions::GameActionBase<GameCommand::stockAquariumTank>
    {
    private:
        RideId _ride{ RideId::GetNull() };
        uint8_t _tank{};
        ObjectEntryIndex _species{ kObjectEntryIndexNull };
        int16_t _delta{};

    public:
        AquariumStockAction() = default;
        AquariumStockAction(RideId ride, uint8_t tank, ObjectEntryIndex species, int16_t delta);

        void AcceptParameters(GameActions::GameActionParameterVisitor& visitor) final;
        uint16_t GetActionFlags() const override;
        void Serialise(DataSerialiser& stream) override;
        GameActions::Result Query(GameState_t& gameState, Park::ParkData& park) const override;
        GameActions::Result Execute(GameState_t& gameState, Park::ParkData& park) const override;
    };
} // namespace OpenRCT2::Zoo
