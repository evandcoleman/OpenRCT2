/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct IStream;
    struct ObjectRepositoryItem;

    // The park the server sends a joining client, and the client's load of it (zoo fork, D-1810). NetworkBase's map
    // packets call these, and so do the multiplayer tests, so the tests transfer the park exactly as the game does.
    // Both log and return false on failure.
    [[nodiscard]] bool SaveParkForNetwork(
        GameState_t& gameState, IStream& stream, const std::vector<const ObjectRepositoryItem*>& objects);
    [[nodiscard]] bool LoadParkFromNetwork(IStream& stream, GameState_t& gameState);
} // namespace OpenRCT2
