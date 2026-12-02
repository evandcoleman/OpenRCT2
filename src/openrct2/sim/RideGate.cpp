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
#include "../localisation/StringIds.h"
#include "../management/Research.h"
#include "../object/ObjectManager.h"
#include "../ride/Ride.h"
#include "../ride/RideData.h"
#include "../ride/RideManager.hpp"
#include "../scenario/ScenarioObjective.h"
#include "../world/tile_element/TileElement.h"
#include "../world/tile_element/TrackElement.h"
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

    bool IsTrackSupportPainted(const GameState_t& gameState, const TileElement* element, const CoordsXY& position)
    {
        if (element == nullptr || element->getType() != TileElementType::track)
            return true;
        auto* context = GetContext();
        return context == nullptr
            || context->GetSimModules().trackSupportsPainted(gameState, *element->asTrack(), TileCoordsXY(position));
    }

    bool IsTrackPieceOffered(const GameState_t& gameState, ride_type_t rideType, TrackElemType piece)
    {
        auto* context = GetContext();
        return context == nullptr || context->GetSimModules().trackPieceOffered(gameState, rideType, piece);
    }

    StringId BuildRefusal(const GameState_t& gameState, const BuildAttempt& attempt)
    {
        auto* context = GetContext();
        return context == nullptr ? kStringIdNone : context->GetSimModules().buildRefusal(gameState, attempt);
    }

    int32_t RideExcitementBonus(const GameState_t& gameState, const Ride& ride)
    {
        auto* context = GetContext();
        return context == nullptr ? 0 : context->GetSimModules().rideExcitementBonus(gameState, ride);
    }

    uint16_t RideVisitTicks(const GameState_t& gameState, const Ride& ride, uint16_t fallback)
    {
        auto* context = GetContext();
        if (context == nullptr)
            return fallback;
        return context->GetSimModules().rideVisitTicks(gameState, ride).value_or(fallback);
    }

    void NotifyRideRemoved(GameState_t& gameState, RideId ride)
    {
        if (auto* context = GetContext(); context != nullptr)
            context->GetSimModules().rideRemoved(gameState, ride);
    }

    void NotifyRideVisitEnded(GameState_t& gameState, const Ride& ride, Guest& guest)
    {
        if (auto* context = GetContext(); context != nullptr)
            context->GetSimModules().rideVisitEnded(gameState, ride, guest);
    }

    std::optional<ViewingText> RideActionText(const GameState_t& gameState, const Guest& guest, const Ride& ride)
    {
        auto* context = GetContext();
        return context == nullptr ? std::nullopt : context->GetSimModules().rideActionText(gameState, guest, ride);
    }

    ResearchCategory EffectiveResearchCategory(const GameState_t& gameState, const ResearchItem& item)
    {
        auto* context = GetContext();
        if (context == nullptr)
            return item.category;
        return context->GetSimModules().researchCategory(gameState, item).value_or(item.category);
    }

    std::optional<ResearchCategory> NewRideTab(const GameState_t& gameState, ride_type_t rideType)
    {
        const auto& descriptor = GetRideTypeDescriptor(rideType);
        if (descriptor.Category == RideCategory::none)
            return std::nullopt;
        const auto own = descriptor.GetResearchCategory();
        const auto item = ResearchItem(Research::EntryType::ride, kObjectEntryIndexNull, rideType, own, 0);
        const auto effective = EffectiveResearchCategory(gameState, item);
        // The window has a tab for each ride category (transport .. shop); a research-only category has none.
        return EnumValue(effective) <= EnumValue(ResearchCategory::shop) ? effective : own;
    }

    StringId ModuleResearchItemCategoryLabel(const GameState_t& gameState, const ResearchItem& item)
    {
        auto* context = GetContext();
        return context != nullptr ? context->GetSimModules().researchItemCategoryLabel(gameState, item) : kStringIdNone;
    }

    bool ListsAsAnimalHouse(const GameState_t& gameState, ObjectEntryIndex rideEntry)
    {
        auto* context = GetContext();
        return context != nullptr && context->GetSimModules().listsAsAnimalHouse(gameState, rideEntry);
    }

    std::optional<ResearchItem> ModuleBundledResearch(const GameState_t& gameState, const ResearchItem& item)
    {
        auto* context = GetContext();
        return context != nullptr ? context->GetSimModules().bundledResearch(gameState, item) : std::nullopt;
    }

    StringId ModuleResearchCategoryLabel(const GameState_t& gameState, ResearchCategory category)
    {
        auto* context = GetContext();
        return context != nullptr ? context->GetSimModules().researchCategoryLabel(gameState, category) : kStringIdNone;
    }

    StringId ResearchCategoryLabel(const GameState_t& gameState, ResearchCategory category)
    {
        // clang-format off
        static constexpr StringId kUpstreamLabels[] = {
            STR_RESEARCH_NEW_TRANSPORT_RIDES, STR_RESEARCH_NEW_GENTLE_RIDES, STR_RESEARCH_NEW_ROLLER_COASTERS,
            STR_RESEARCH_NEW_THRILL_RIDES,    STR_RESEARCH_NEW_WATER_RIDES,  STR_RESEARCH_NEW_SHOPS_AND_STALLS,
            STR_RESEARCH_NEW_SCENERY_AND_THEMING,
        };
        // clang-format on
        if (const auto label = ModuleResearchCategoryLabel(gameState, category); label != kStringIdNone)
            return label;
        const auto index = EnumValue(category);
        if (index < std::size(kUpstreamLabels))
            return kUpstreamLabels[index];
        auto* context = GetContext();
        const auto* provider = context != nullptr ? context->GetSimModules().research().forCategory(category) : nullptr;
        return provider != nullptr ? provider->categoryName() : kStringIdEmpty;
    }

    std::vector<ResearchCategory> ResearchPriorityRows(bool ridesHidden, bool hasModuleResearch)
    {
        std::vector<ResearchCategory> rows;
        for (auto cat = EnumValue(ResearchCategory::transport); cat <= EnumValue(ResearchCategory::sceneryGroup); cat++)
        {
            const auto category = static_cast<ResearchCategory>(cat);
            if (IsResearchCategoryShown(category, ridesHidden))
                rows.push_back(category);
        }
        if (hasModuleResearch)
            rows.push_back(ResearchCategory::module);
        return rows;
    }

    std::vector<ResearchCategory> ResearchPriorityRows(const GameState_t& gameState, bool hasModuleResearch)
    {
        const bool ridesHidden = RidesHidden(gameState);
        auto rows = ResearchPriorityRows(ridesHidden, false);
        // A hidden category the module labels is borrowed for its own items (the zoo's Care & enrichment, D-3315).
        if (ridesHidden)
        {
            for (auto cat = EnumValue(ResearchCategory::transport); cat <= EnumValue(ResearchCategory::sceneryGroup); cat++)
            {
                const auto category = static_cast<ResearchCategory>(cat);
                if (!IsResearchCategoryShown(category, ridesHidden)
                    && ModuleResearchCategoryLabel(gameState, category) != kStringIdNone)
                    rows.push_back(category);
            }
        }
        if (hasModuleResearch)
            rows.push_back(ResearchCategory::module);
        return rows;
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
        if (!ridesHidden)
            return true;
        switch (category)
        {
            case ResearchCategory::rollercoaster:
            case ResearchCategory::thrill:
            case ResearchCategory::water:
                return false;
            default:
                return true;
        }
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
