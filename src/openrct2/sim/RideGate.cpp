/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "RideGate.h"

#include "../Context.h"
#include "SimModule.h"

namespace OpenRCT2::Sim
{
    bool RidesHidden(const GameState_t& gameState)
    {
        auto* context = GetContext();
        return context != nullptr && context->GetSimModules().ridesHidden(gameState);
    }
} // namespace OpenRCT2::Sim
