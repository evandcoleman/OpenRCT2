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
     * Sells one animal (M9, D-1908): it leaves the park and the park is refunded SaleValue for its species price,
     * life stage and welfare, booked to ExpenditureType::animalTrade (nothing in a park without money). An enclosure
     * left without animals dissolves on the next recompute, as with AnimalRemoveAction, which stays the free removal.
     */
    class AnimalSellAction final : public GameActions::GameActionBase<GameCommand::sellAnimal>
    {
    private:
        EntityId _animalId{ EntityId::GetNull() };

    public:
        AnimalSellAction() = default;
        explicit AnimalSellAction(EntityId animalId);

        void AcceptParameters(GameActions::GameActionParameterVisitor& visitor) final;
        void Serialise(DataSerialiser& stream) override;
        GameActions::Result Query(GameState_t& gameState, Park::ParkData& park) const override;
        GameActions::Result Execute(GameState_t& gameState, Park::ParkData& park) const override;
    };
} // namespace OpenRCT2::Zoo
