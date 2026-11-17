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

#include <cstdint>

namespace OpenRCT2::Zoo
{
    // Hard cap on animals in a park (PLAN open question 11, performance budget).
    constexpr uint16_t kMaxAnimalsInPark = 1000;
    // Entity headroom kept for guests and staff, matching StaffHireNewAction.
    constexpr uint16_t kMinFreeEntitiesForAnimal = 400;

    struct AnimalPlaceActionResult
    {
        EntityId animalId = EntityId::GetNull();
    };

    /**
     * Buys an animal of a loaded species and puts it at the centre of a tile inside a fully
     * fenced region. The first animal in a region creates its enclosure (D-102). Charged as
     * landscaping until M4 adds an animal purchase expenditure.
     */
    class AnimalPlaceAction final : public GameActions::GameActionBase<GameCommand::placeAnimal>
    {
    private:
        CoordsXY _loc;
        ObjectEntryIndex _species{ kObjectEntryIndexNull };

    public:
        AnimalPlaceAction() = default;
        AnimalPlaceAction(const CoordsXY& loc, ObjectEntryIndex species);

        void AcceptParameters(GameActions::GameActionParameterVisitor& visitor) final;
        void Serialise(DataSerialiser& stream) override;
        GameActions::Result Query(GameState_t& gameState, Park::ParkData& park) const override;
        GameActions::Result Execute(GameState_t& gameState, Park::ParkData& park) const override;

    private:
        GameActions::Result QueryExecute(GameState_t& gameState, bool execute) const;
    };
} // namespace OpenRCT2::Zoo
