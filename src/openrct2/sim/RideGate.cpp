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
#include "../management/Award.h"
#include "../management/Research.h"
#include "SimModule.h"

namespace OpenRCT2::Sim
{
    bool RidesHidden(const GameState_t& gameState)
    {
        auto* context = GetContext();
        return context != nullptr && context->GetSimModules().ridesHidden(gameState);
    }

    bool IsRideAward(AwardType type)
    {
        switch (type)
        {
            case AwardType::bestRollerCoasters:
            case AwardType::bestValue:
            case AwardType::worstValue:
            case AwardType::bestWaterRides:
            case AwardType::bestCustomDesignedRides:
            case AwardType::mostDazzlingRideColours:
            case AwardType::mostDisappointing:
            case AwardType::bestGentleRides:
                return true;
            default:
                return false;
        }
    }

    bool IsRideResearchCategory(ResearchCategory category)
    {
        switch (category)
        {
            case ResearchCategory::transport:
            case ResearchCategory::gentle:
            case ResearchCategory::rollercoaster:
            case ResearchCategory::thrill:
            case ResearchCategory::water:
                return true;
            default:
                return false;
        }
    }
} // namespace OpenRCT2::Sim
