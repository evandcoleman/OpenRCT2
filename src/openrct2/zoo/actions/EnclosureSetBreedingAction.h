/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../actions/GameAction.hpp"
#include "../ZooIdentifiers.h"

namespace OpenRCT2::Zoo
{
    // Switches breeding in one enclosure on or off (M9, D-1910). Females already expecting still give birth.
    class EnclosureSetBreedingAction final : public GameActions::GameActionBase<GameCommand::setEnclosureBreeding>
    {
    private:
        EnclosureId _enclosure{ EnclosureId::GetNull() };
        bool _allowed{ true };

    public:
        EnclosureSetBreedingAction() = default;
        EnclosureSetBreedingAction(EnclosureId enclosure, bool allowed);

        void AcceptParameters(GameActions::GameActionParameterVisitor& visitor) final;
        void Serialise(DataSerialiser& stream) override;
        [[nodiscard]] uint16_t GetActionFlags() const override;
        GameActions::Result Query(GameState_t& gameState, Park::ParkData& park) const override;
        GameActions::Result Execute(GameState_t& gameState, Park::ParkData& park) const override;
    };
} // namespace OpenRCT2::Zoo
