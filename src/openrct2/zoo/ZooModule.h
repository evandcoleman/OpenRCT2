/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../actions/GameActionRunner.h"
#include "../object/ObjectTypes.h"
#include "../sim/SimModule.h"
#include "awards/ZooAwards.h"
#include "lifecycle/PopulationLimits.h"
#include "guest/EnclosureAttractionProvider.h"
#include "research/AnimalResearch.h"

#include <functional>
#include <optional>
#include <string_view>

namespace OpenRCT2::Zoo
{
    class AnimalObject;

    /**
     * The zoo's park-sim module: keeps ZooState up to date. It listens to every executed
     * game action and marks enclosures dirty; the next zoo tick (and every park load)
     * recomputes them, with animals as the occupants. Each tick it then updates every animal
     * in entity list order.
     */
    class ZooModule final : public Sim::ISimModule
    {
    public:
        static constexpr std::string_view kId = "zoo";

        using SpeciesLookup = Zoo::SpeciesLookup;

        // Looks species up in the context's object manager.
        ZooModule();
        explicit ZooModule(PopulationLimits limits);
        explicit ZooModule(SpeciesLookup speciesLookup, PopulationLimits limits = {});

        [[nodiscard]] std::string_view id() const override
        {
            return kId;
        }
        void onTick(GameState_t& gameState) override;
        void onReset(GameState_t& gameState) override;
        void onPostLoad(GameState_t& gameState) override;
        // Chunk 0x40 (ZooParkChunk): the enclosure registry. Animals are in the entities chunk.
        void readWriteChunk(OrcaStream& os, GameState_t& gameState) override;
        // The animal (EntityType::animal).
        void registerEntityTypes(EntityTypeRegistry& entityTypes) override;
        // The zookeeper (StaffType::zookeeper).
        void registerStaffTypes(StaffTypeRegistry& staffTypes) override;
        // AnimalPlaceAction, AnimalRemoveAction and EnclosureSetBreedingAction.
        void registerActions(GameActions::ModuleActionRegistry& actions) override;
        // AnimalObject (ObjectType::animal, JSON "animal").
        void registerObjectTypes(ObjectFactory::ModuleObjectTypeRegistry& objectTypes) override;
        // ScAnimal, the plugin API class for animals.
        void registerScriptBindings(Scripting::ScriptEntityBindingRegistry& bindings) override;
        void registerAttractions(Sim::AttractionRegistry& attractions) override;
        // Species as research items (D-1704).
        void registerResearch(Sim::ResearchRegistry& research) override;
        void registerAwards(Sim::AwardRegistry& awards) override;
        [[nodiscard]] std::optional<Scenario::ObjectiveStatus> checkObjective(
            const Scenario::Objective& objective, const Park::ParkData& park, const GameState_t& gameState) const override;
        bool formatObjective(const Scenario::Objective& objective, Formatter& ft) const override;
        [[nodiscard]] Sim::AttractionContribution attractionContribution(const GameState_t& gameState) const override;
        // In a zoo park (any species loaded, D-1801) unless its ridesEnabled flag is on (D-1802).
        [[nodiscard]] bool hidesRides(const GameState_t& gameState) const override;
        // The zoo objectives, in a zoo park only.
        [[nodiscard]] std::vector<Sim::ModuleObjectiveOption> objectiveOptions(const GameState_t& gameState) const override;

    private:
        void updateAnimals(GameState_t& gameState);

        SpeciesLookup _speciesLookup;
        PopulationLimits _limits;
        EnclosureAttractionProvider _attractions;
        AnimalResearchProvider _research;
        ZooAwardProvider _awards;
        GameActions::ExecuteListenerSubscription _actionListener;
    };
} // namespace OpenRCT2::Zoo
