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
#include "../lifecycle/PopulationLimits.h"

#include <cstdint>

namespace OpenRCT2::Zoo
{

    struct AnimalPlaceActionResult
    {
        EntityId animalId = EntityId::GetNull();
    };

    /**
     * Buys an animal of a loaded species and puts it at the centre of a tile inside a fully
     * fenced region. The first animal in a region creates its enclosure (D-102). Charged as
     * landscaping until M4 adds an animal purchase expenditure. A species with a lifecycle arrives
     * as a young adult with a lifespan from its entity id; its sex is the one given, or with
     * kAutoSex the rarer one among its species in the pen, female on a tie (D-1904).
     */
    class AnimalPlaceAction final : public GameActions::GameActionBase<GameCommand::placeAnimal>
    {
    public:
        // Lets the action pick the sex (D-1904); otherwise 0 female or 1 male (AnimalSex).
        static constexpr uint8_t kAutoSex = 0xFF;

    private:
        CoordsXY _loc;
        ObjectEntryIndex _species{ kObjectEntryIndexNull };
        uint8_t _sex{ kAutoSex };

    public:
        AnimalPlaceAction() = default;
        AnimalPlaceAction(const CoordsXY& loc, ObjectEntryIndex species, uint8_t sex = kAutoSex);

        void AcceptParameters(GameActions::GameActionParameterVisitor& visitor) final;
        void Serialise(DataSerialiser& stream) override;
        GameActions::Result Query(GameState_t& gameState, Park::ParkData& park) const override;
        GameActions::Result Execute(GameState_t& gameState, Park::ParkData& park) const override;

    private:
        GameActions::Result QueryExecute(GameState_t& gameState, bool execute) const;
    };
} // namespace OpenRCT2::Zoo
