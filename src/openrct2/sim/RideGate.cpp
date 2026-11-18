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
#include "../core/EnumUtils.hpp"
#include "../entity/Staff.h"
#include "../management/Research.h"
#include "../object/ObjectManager.h"
#include "../ride/Ride.h"
#include "../ride/RideData.h"
#include "../ride/RideManager.hpp"
#include "../scenario/ScenarioObjective.h"
#include "SimModule.h"

#include <algorithm>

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

    bool IsRideTypeAllowed(const GameState_t& gameState, ride_type_t rideType, ObjectEntryIndex rideEntry)
    {
        auto* context = GetContext();
        if (context == nullptr)
            return true;
        const auto* rideObject = context->GetObjectManager().GetLoadedObject(ObjectType::ride, rideEntry);
        return context->GetSimModules().rideTypeAllowed(gameState, rideType, rideObject);
    }

    bool IsResearchItemOffered(const GameState_t& gameState, const ResearchItem& item)
    {
        return item.type != Research::EntryType::ride || IsRideTypeAllowed(gameState, item.baseRideType, item.entryIndex);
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

namespace OpenRCT2::Sim
{
    std::vector<ResearchCategory> VisibleNewRideTabs(bool ridesHidden)
    {
        std::vector<ResearchCategory> tabs;
        for (auto cat = EnumValue(ResearchCategory::transport); cat <= EnumValue(ResearchCategory::shop); cat++)
        {
            const auto category = static_cast<ResearchCategory>(cat);
            if (IsResearchCategoryShown(category, ridesHidden))
                tabs.push_back(category);
        }
        return tabs;
    }

    bool IsResearchCategoryShown(ResearchCategory category, bool ridesHidden)
    {
        return !ridesHidden || !IsRideResearchCategory(category);
    }

    bool IsRideObjective(Scenario::ObjectiveType type)
    {
        using Scenario::ObjectiveType;
        switch (type)
        {
            case ObjectiveType::buildTheBest:
            case ObjectiveType::tenRollercoasters:
            case ObjectiveType::monthlyRideIncome:
            case ObjectiveType::tenRollercoastersLength:
            case ObjectiveType::finishFiveRollercoasters:
                return true;
            default:
                return false;
        }
    }

    bool IsObjectiveAllowed(Scenario::ObjectiveType type, bool ridesHidden, bool noMoney, bool ridePricesUnlocked)
    {
        const bool allowedByMoneyUsage = !noMoney || !Scenario::ObjectiveNeedsMoney(type);
        // This objective can only work if the player can ask money for rides.
        const bool allowedByPaymentSettings = type != Scenario::ObjectiveType::monthlyRideIncome || ridePricesUnlocked;
        return allowedByMoneyUsage && allowedByPaymentSettings && !(ridesHidden && IsRideObjective(type));
    }

    bool IsObjectiveOffered(Scenario::ObjectiveType type, bool ridesHidden, bool noMoney, bool ridePricesUnlocked)
    {
        using Scenario::ObjectiveType;
        // Module objectives are offered through the module's own options (D-1706, D-1809).
        if (type == ObjectiveType::none || type == ObjectiveType::buildTheBest || type == ObjectiveType::module)
            return false;
        return IsObjectiveAllowed(type, ridesHidden, noMoney, ridePricesUnlocked);
    }

    bool IsStaffHireable(StaffType type, bool ridesHidden, const GameState_t& gameState)
    {
        if (type != StaffType::mechanic || !ridesHidden)
            return true;
        const auto rides = RideManager(gameState);
        return std::any_of(rides.begin(), rides.end(), [](const Ride& ride) { return ride.canBreakDown(); });
    }
} // namespace OpenRCT2::Sim
