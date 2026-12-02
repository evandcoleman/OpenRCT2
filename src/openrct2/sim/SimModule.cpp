/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "SimModule.h"

#include "../actions/GameActionRegistry.h"
#include "../core/Guard.hpp"
#include "../entity/EntityTypeRegistry.h"
#include "../entity/StaffTypeRegistry.h"
#include "../object/ObjectFactory.h"
#include "../ride/Ride.h"
#include "../ride/RideData.h"
#include "../scenario/ScenarioObjective.h"
#include "../scripting/ScriptEntityBindings.h"

#include <algorithm>
#include <iterator>

namespace OpenRCT2::Sim
{
    ISimModule& SimModuleRegistry::add(std::unique_ptr<ISimModule> module)
    {
        Guard::ArgumentNotNull(module.get());
        _modules.push_back(std::move(module));
        _modules.back()->registerEntityTypes(GetEntityTypeRegistry());
        _modules.back()->registerStaffTypes(GetStaffTypeRegistry());
        _modules.back()->registerActions(GameActions::GetModuleActionRegistry());
        _modules.back()->registerObjectTypes(ObjectFactory::GetModuleObjectTypeRegistry());
#ifdef ENABLE_SCRIPTING
        _modules.back()->registerScriptBindings(Scripting::GetScriptEntityBindingRegistry());
#endif
        _modules.back()->registerAttractions(_attractions);
        _modules.back()->registerAwards(_awards);
        _modules.back()->registerResearch(_research);
        return *_modules.back();
    }

    ISimModule* SimModuleRegistry::find(std::string_view id) const
    {
        for (const auto& module : _modules)
        {
            if (module->id() == id)
                return module.get();
        }
        return nullptr;
    }

    void SimModuleRegistry::tick(GameState_t& gameState)
    {
        for (auto& module : _modules)
            module->onTick(gameState);
    }

    void SimModuleRegistry::reset(GameState_t& gameState)
    {
        for (auto& module : _modules)
            module->onReset(gameState);
    }

    AttractionContribution SimModuleRegistry::attractionContribution(const GameState_t& gameState) const
    {
        AttractionContribution total;
        for (const auto& module : _modules)
            total += module->attractionContribution(gameState);
        return total;
    }

    std::optional<Scenario::ObjectiveStatus> SimModuleRegistry::checkObjective(
        const Scenario::Objective& objective, const Park::ParkData& park, const GameState_t& gameState) const
    {
        for (const auto& module : _modules)
        {
            if (auto status = module->checkObjective(objective, park, gameState))
                return status;
        }
        return std::nullopt;
    }

    bool SimModuleRegistry::formatObjective(const Scenario::Objective& objective, Formatter& ft) const
    {
        for (const auto& module : _modules)
        {
            if (module->formatObjective(objective, ft))
                return true;
        }
        return false;
    }

    bool SimModuleRegistry::ridesHidden(const GameState_t& gameState) const
    {
        return std::any_of(
            _modules.begin(), _modules.end(), [&gameState](const auto& module) { return module->hidesRides(gameState); });
    }

    bool SimModuleRegistry::rideTypeAllowed(
        const GameState_t& gameState, ride_type_t rideType, const Object* rideObject) const
    {
        bool hidden = false;
        for (const auto& module : _modules)
        {
            if (!module->hidesRides(gameState))
                continue;
            hidden = true;
            if (module->allowsRideType(gameState, rideType, rideObject))
                return true;
        }
        return !hidden;
    }

    std::optional<ResearchCategory> SimModuleRegistry::researchCategory(
        const GameState_t& gameState, const ResearchItem& item) const
    {
        for (const auto& module : _modules)
        {
            if (auto category = module->researchCategory(gameState, item))
                return category;
        }
        return std::nullopt;
    }

    StringId SimModuleRegistry::researchItemCategoryLabel(const GameState_t& gameState, const ResearchItem& item) const
    {
        for (const auto& module : _modules)
        {
            if (const auto label = module->researchItemCategoryLabel(gameState, item); label != kStringIdNone)
                return label;
        }
        return kStringIdNone;
    }

    bool SimModuleRegistry::listsAsAnimalHouse(const GameState_t& gameState, ObjectEntryIndex rideEntry) const
    {
        return std::any_of(_modules.begin(), _modules.end(), [&](const auto& module) {
            return module->listsAsAnimalHouse(gameState, rideEntry);
        });
    }

    std::optional<ResearchItem> SimModuleRegistry::bundledResearch(const GameState_t& gameState, const ResearchItem& item) const
    {
        for (const auto& module : _modules)
        {
            if (auto bundled = module->bundledResearch(gameState, item); bundled.has_value())
                return bundled;
        }
        return std::nullopt;
    }

    StringId SimModuleRegistry::researchCategoryLabel(const GameState_t& gameState, ResearchCategory category) const
    {
        for (const auto& module : _modules)
        {
            if (const auto label = module->researchCategoryLabel(gameState, category); label != kStringIdNone)
                return label;
        }
        return kStringIdNone;
    }

    bool SimModuleRegistry::trackPieceOffered(const GameState_t& gameState, ride_type_t rideType, TrackElemType piece) const
    {
        return std::ranges::all_of(
            _modules, [&](const auto& module) { return module->offersTrackPiece(gameState, rideType, piece); });
    }

    StringId SimModuleRegistry::buildRefusal(const GameState_t& gameState, const BuildAttempt& attempt) const
    {
        for (const auto& module : _modules)
        {
            if (const auto message = module->refusesBuild(gameState, attempt); message != kStringIdNone)
                return message;
        }
        return kStringIdNone;
    }

    std::optional<uint16_t> SimModuleRegistry::rideVisitTicks(const GameState_t& gameState, const Ride& ride) const
    {
        for (const auto& module : _modules)
        {
            if (auto ticks = module->rideVisitTicks(gameState, ride))
                return ticks;
        }
        return std::nullopt;
    }

    int32_t SimModuleRegistry::rideExcitementBonus(const GameState_t& gameState, const Ride& ride) const
    {
        int32_t total = 0;
        for (const auto& module : _modules)
            total += module->rideExcitementBonus(gameState, ride);
        return total;
    }

    bool SimModuleRegistry::trackSupportsPainted(
        const GameState_t& gameState, const TrackElement& track, const TileCoordsXY& tile) const
    {
        return std::all_of(_modules.begin(), _modules.end(), [&](const auto& module) {
            return module->paintsTrackSupports(gameState, track, tile);
        });
    }

    bool ISimModule::allowsRideType(const GameState_t&, ride_type_t rideType, const Object*) const
    {
        return rideType < RIDE_TYPE_COUNT && GetRideTypeDescriptor(rideType).flags.has(RtdFlag::isShopOrFacility);
    }

    std::vector<ModuleObjectiveOption> SimModuleRegistry::objectiveOptions(const GameState_t& gameState) const
    {
        std::vector<ModuleObjectiveOption> options;
        for (const auto& module : _modules)
        {
            auto own = module->objectiveOptions(gameState);
            options.insert(options.end(), std::make_move_iterator(own.begin()), std::make_move_iterator(own.end()));
        }
        return options;
    }

    void SimModuleRegistry::postLoad(GameState_t& gameState)
    {
        for (auto& module : _modules)
            module->onPostLoad(gameState);
    }

    void SimModuleRegistry::scenarioReset(GameState_t& gameState)
    {
        for (auto& module : _modules)
            module->onScenarioReset(gameState);
    }

    void SimModuleRegistry::rideRemoved(GameState_t& gameState, RideId ride)
    {
        for (auto& module : _modules)
            module->onRideRemoved(gameState, ride);
    }

    void SimModuleRegistry::rideVisitEnded(GameState_t& gameState, const Ride& ride, Guest& guest)
    {
        for (auto& module : _modules)
            module->onRideVisitEnded(gameState, ride, guest);
    }

    std::optional<ViewingText> SimModuleRegistry::rideActionText(
        const GameState_t& gameState, const Guest& guest, const Ride& ride) const
    {
        for (const auto& module : _modules)
        {
            if (auto text = module->rideActionText(gameState, guest, ride))
                return text;
        }
        return std::nullopt;
    }

    void SimModuleRegistry::readWriteChunks(OrcaStream& os, GameState_t& gameState)
    {
        for (auto& module : _modules)
            module->readWriteChunk(os, gameState);
    }
} // namespace OpenRCT2::Sim
