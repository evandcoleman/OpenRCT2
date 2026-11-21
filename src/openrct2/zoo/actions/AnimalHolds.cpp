/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalHolds.h"

#include "../../GameState.h"
#include "../../actions/GameActionRunner.h"
#include "../../network/Network.h"
#include "../ZooState.h"
#include "AnimalMoveAction.h"

#include <algorithm>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        NetworkModeProbe sProbe = nullptr;
    }

    void SetNetworkModeProbe(NetworkModeProbe probe)
    {
        sProbe = probe;
    }

    Network::Mode CurrentNetworkMode()
    {
        return sProbe != nullptr ? sProbe() : Network::GetMode();
    }

    void ReleaseHoldsOf(GameState_t& gameState, int32_t player)
    {
        // Copied: each cancel erases its hold from the list. A hold whose animal is gone (sold, died) is just dropped.
        std::vector<AnimalHold> mine;
        for (const auto& hold : GetZooState(gameState).animalHolds)
        {
            if (hold.player == player)
                mine.push_back(hold);
        }
        for (const auto& hold : mine)
        {
            AnimalMoveAction cancel(AnimalMoveStep::cancel, hold.animal);
            cancel.SetPlayer(Network::PlayerId_t{ player });
            GameActions::Execute(&cancel, gameState);
        }
        std::erase_if(GetZooState(gameState).animalHolds, [&](const AnimalHold& hold) { return hold.player == player; });
    }
} // namespace OpenRCT2::Zoo
