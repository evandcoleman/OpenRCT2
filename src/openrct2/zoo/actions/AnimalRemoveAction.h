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
    // Removes one animal. An enclosure left without animals dissolves on the next recompute.
    class AnimalRemoveAction final : public GameActions::GameActionBase<GameCommand::removeAnimal>
    {
    private:
        EntityId _animalId{ EntityId::GetNull() };

    public:
        AnimalRemoveAction() = default;
        explicit AnimalRemoveAction(EntityId animalId);

        void AcceptParameters(GameActions::GameActionParameterVisitor& visitor) final;
        void Serialise(DataSerialiser& stream) override;
        GameActions::Result Query(GameState_t& gameState, Park::ParkData& park) const override;
        GameActions::Result Execute(GameState_t& gameState, Park::ParkData& park) const override;
    };
} // namespace OpenRCT2::Zoo
