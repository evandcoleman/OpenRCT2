/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooModule.h"

#include "../GameState.h"
#include "ZooState.h"

namespace OpenRCT2::Zoo
{
    ZooModule::ZooModule()
        : _actionListener([](GameState_t& gameState, const GameActions::GameAction&, const GameActions::Result&) {
            GetZooState(gameState).enclosuresDirty = true;
        })
    {
    }

    void ZooModule::onTick(GameState_t&)
    {
    }

    void ZooModule::onReset(GameState_t&)
    {
    }

    void ZooModule::onPostLoad(GameState_t&)
    {
    }
} // namespace OpenRCT2::Zoo
