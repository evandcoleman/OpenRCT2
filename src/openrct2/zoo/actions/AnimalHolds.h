/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../network/NetworkTypes.h"

#include <cstdint>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    /**
     * Whether an animal that is held when a park is read stays held (D-3486). A single-player load or a host loading
     * a save puts it back: the player's hand is not in the file, and a host's hold records were just reset, so nobody
     * could release it. The map a server sends a joining client is read in client mode and must keep it, because the
     * flag is checksummed and the server's animal is still held.
     */
    [[nodiscard]] constexpr bool HoldSurvivesLoadIn(Network::Mode mode)
    {
        return mode == Network::Mode::client;
    }

    // What mode the network is in while a park is read. The real answer is Network::GetMode(); a test points it
    // elsewhere to read a park as a joining client does. nullptr restores the real one.
    using NetworkModeProbe = Network::Mode (*)();
    void SetNetworkModeProbe(NetworkModeProbe probe);
    [[nodiscard]] Network::Mode CurrentNetworkMode();

    /**
     * Puts back every animal `player` has picked up, as upstream cancels a disconnected player's peep pickup
     * (NetworkBase::ServerClientDisconnected). Runs the cancel as a game action, so every peer sees it.
     */
    void ReleaseHoldsOf(GameState_t& gameState, int32_t player);
} // namespace OpenRCT2::Zoo
