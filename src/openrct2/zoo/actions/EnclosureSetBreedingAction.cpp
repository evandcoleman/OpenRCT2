/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EnclosureSetBreedingAction.h"

#include "../../GameState.h"
#include "../../core/DataSerialiser.h"
#include "../../localisation/StringIds.h"
#include "../ZooState.h"

namespace OpenRCT2::Zoo
{
    using GameActions::Result;
    using GameActions::Status;

    EnclosureSetBreedingAction::EnclosureSetBreedingAction(EnclosureId enclosure, bool allowed)
        : _enclosure(enclosure)
        , _allowed(allowed)
    {
    }

    void EnclosureSetBreedingAction::AcceptParameters(GameActions::GameActionParameterVisitor& visitor)
    {
        visitor.Visit("enclosure", _enclosure);
        visitor.Visit("allowed", _allowed);
    }

    void EnclosureSetBreedingAction::Serialise(DataSerialiser& stream)
    {
        GameAction::Serialise(stream);
        stream << DS_TAG(_enclosure) << DS_TAG(_allowed);
    }

    uint16_t EnclosureSetBreedingAction::GetActionFlags() const
    {
        return GameAction::GetActionFlags() | GameActions::Flags::AllowWhilePaused;
    }

    Result EnclosureSetBreedingAction::Query(GameState_t& gameState, Park::ParkData&) const
    {
        if (GetZooState(gameState).enclosures.get(_enclosure) == nullptr)
            return Result(Status::invalidParameters, STR_ZOO_CANT_CHANGE_BREEDING, STR_ZOO_ENCLOSURE_NOT_FOUND);
        return Result();
    }

    Result EnclosureSetBreedingAction::Execute(GameState_t& gameState, Park::ParkData& park) const
    {
        auto result = Query(gameState, park);
        if (result.error != Status::ok)
            return result;
        GetZooState(gameState).enclosures.setBreedingAllowed(_enclosure, _allowed);
        return result;
    }
} // namespace OpenRCT2::Zoo
