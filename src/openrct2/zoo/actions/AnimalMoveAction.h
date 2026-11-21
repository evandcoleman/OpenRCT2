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
#include "../../world/Location.hpp"

#include <cstdint>

namespace OpenRCT2::Zoo
{
    // The welfare stress one move adds (D-3482): a day's recovery (kStressStep), so one move a day leaves no trace the
    // next morning, and four in a day take an animal to the most stress can take (kMaxStress).
    constexpr uint8_t kAnimalMoveStress = 8;

    enum class AnimalMoveStep : uint8_t
    {
        pickUp, // the animal leaves the world and follows the player's cursor
        place,  // dropped on `loc`, through the same checks as buying and placing one
        cancel, // put back exactly where it stood; a no-op for an animal that is not picked up
    };

    /**
     * Moves an animal to another pen in three steps, as upstream moves a peep (PeepPickupAction) (D-3480). The held state
     * lives on the animal (Animal::isHeld), not on the player, so the steps are plain game-action state and replay and
     * network play need nothing else. A refused `place` leaves the animal held: the player tries another tile or cancels.
     * Free; a completed move adds kAnimalMoveStress of welfare stress.
     */
    class AnimalMoveAction final : public GameActions::GameActionBase<GameCommand::moveAnimal>
    {
    private:
        AnimalMoveStep _step{ AnimalMoveStep::pickUp };
        EntityId _animalId{ EntityId::GetNull() };
        CoordsXY _loc;

    public:
        AnimalMoveAction() = default;
        AnimalMoveAction(AnimalMoveStep step, EntityId animalId, const CoordsXY& loc = {});

        void AcceptParameters(GameActions::GameActionParameterVisitor& visitor) final;
        // As upstream's pickup: a paused park can still be tidied.
        uint16_t GetActionFlags() const override;
        void Serialise(DataSerialiser& stream) override;
        GameActions::Result Query(GameState_t& gameState, Park::ParkData& park) const override;
        GameActions::Result Execute(GameState_t& gameState, Park::ParkData& park) const override;
    };
} // namespace OpenRCT2::Zoo
