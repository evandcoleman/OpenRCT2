/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooModule.h"

#include "../Context.h"
#include "../GameState.h"
#include "../actions/GameActionRegistry.h"
#include "../entity/EntityList.h"
#include "../entity/EntityTypeRegistry.h"
#include "../entity/StaffTypeRegistry.h"
#include "../object/ObjectFactory.h"
#include "../object/ObjectManager.h"
#include "../scripting/ScriptEntityBindings.h"
#include "ZooState.h"
#include "actions/AnimalPlaceAction.h"
#include "actions/AnimalRemoveAction.h"
#include "enclosure/BarrierSecurity.h"
#include "enclosure/EnclosureMapView.h"
#include "entity/Animal.h"
#include "entity/AnimalEntityType.h"
#include "object/AnimalObject.h"
#include "guest/GuestFear.h"
#include "park/ZooParkChunk.h"
#include "scripting/ScAnimal.hpp"
#include "staff/ZookeeperStaffType.h"
#include "welfare/Habitat.h"
#include "welfare/WelfareTargets.h"

#include <algorithm>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Animals, in entity list (id) order, are the occupants that keep enclosures alive (D-102, D-104).
        void RecomputeEnclosures(GameState_t& gameState, const SpeciesLookup& speciesLookup)
        {
            auto& zoo = GetZooState(gameState);
            zoo.enclosuresDirty = false;

            std::vector<Animal*> animals;
            std::vector<Occupant> occupants;
            std::vector<uint8_t> strengths;
            for (auto* animal : EntityList<Animal>())
            {
                animals.push_back(animal);
                const TileCoordsXY tile{ CoordsXY{ animal->x, animal->y } };
                // An unhoused animal still standing in a pen (its fence too weak for it, D-1406) speaks
                // for that pen, so the pen keeps its id rather than being re-created each recompute.
                const auto previous = animal->enclosure.IsNull()
                    ? zoo.enclosures.findByTile(tile).value_or(EnclosureId::GetNull())
                    : animal->enclosure;
                occupants.push_back({ previous, tile });
                const auto* species = speciesLookup(animal->speciesIndex);
                strengths.push_back(
                    species == nullptr ? kMinAnimalBarrierStrength : species->getSpecies().habitat.barrierStrength);
            }
            if (zoo.enclosures.all().empty() && occupants.empty())
            {
                zoo.habitats.clear();
                zoo.welfareTargets.clear();
                return;
            }

            const EnclosureMapView map;
            const auto assignment = UnhouseWhereBarriersAreTooWeak(
                map, zoo.enclosures, zoo.enclosures.recompute(map, occupants), strengths);
            for (size_t i = 0; i < animals.size(); i++)
                animals[i]->enclosure = assignment[i];

            // Water and enrichment follow the map, which only changes through actions (D-1003).
            zoo.habitats.clear();
            for (const auto& enclosure : zoo.enclosures.all())
                zoo.habitats.push_back(ScanHabitat(enclosure, map, LoadedSceneryHasTag));
            // Who lives where only changes through actions too (placing, removing, a pen opening).
            zoo.welfareTargets = ComputeWelfareTargets(zoo.habitats, CountAnimalsBySpecies(), speciesLookup, LoadedSurfaceIndex);
        }

        uint16_t HousematesOf(const std::vector<EnclosureHeadcount>& headcounts, EnclosureId enclosure)
        {
            const auto it = std::lower_bound(
                headcounts.begin(), headcounts.end(), enclosure,
                [](const EnclosureHeadcount& h, EnclosureId id) { return h.enclosure < id; });
            return it != headcounts.end() && it->enclosure == enclosure ? it->animals : 0;
        }

        const AnimalObject* LookUpLoadedSpecies(ObjectEntryIndex index)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        }
    } // namespace

    ZooModule::ZooModule()
        : ZooModule(LookUpLoadedSpecies)
    {
    }

    ZooModule::ZooModule(SpeciesLookup speciesLookup)
        : _speciesLookup(std::move(speciesLookup))
        , _attractions(_speciesLookup)
        , _actionListener([](GameState_t& gameState, const GameActions::GameAction& action, const GameActions::Result&) {
            // Ghosts are build-tool previews: the detector ignores them, so they never change an enclosure.
            if (action.GetFlags().has(GameActions::CommandFlag::ghost))
                return;
            GetZooState(gameState).enclosuresDirty = true;
        })
    {
    }

    void ZooModule::onTick(GameState_t& gameState)
    {
        if (GetZooState(gameState).enclosuresDirty)
            RecomputeEnclosures(gameState, _speciesLookup);
        updateAnimals(gameState);
        ScareGuestsNearEscapedAnimals(gameState);
    }

    void ZooModule::updateAnimals(GameState_t& gameState)
    {
        auto& zoo = GetZooState(gameState);
        const EnclosureMapView map;
        const auto headcounts = CountAnimalsByEnclosure();
        for (auto* animal : EntityList<Animal>())
        {
            AnimalEnvironment env{ _speciesLookup(animal->speciesIndex),
                                   zoo.enclosures,
                                   map,
                                   gameState.currentTicks,
                                   zoo.findHabitat(animal->enclosure),
                                   HousematesOf(headcounts, animal->enclosure) };
            if (const auto* targets = zoo.findWelfareTargets(animal->enclosure, animal->speciesIndex))
            {
                env.habitatTarget = targets->habitat.overall;
                env.socialTarget = targets->social;
            }
            animal->update(env);
        }
    }

    void ZooModule::registerEntityTypes(EntityTypeRegistry& entityTypes)
    {
        entityTypes.add(GetAnimalEntityTypeDescriptor());
    }

    void ZooModule::registerStaffTypes(StaffTypeRegistry& staffTypes)
    {
        staffTypes.add(GetZookeeperStaffTypeDescriptor());
    }

    void ZooModule::registerActions(GameActions::ModuleActionRegistry& actions)
    {
        // Same names as the core registry's REGISTER_ACTION gave them in M1.
        actions.add<AnimalPlaceAction>("Zoo::AnimalPlaceAction", "animalplace");
        actions.add<AnimalRemoveAction>("Zoo::AnimalRemoveAction", "animalremove");
    }

    void ZooModule::registerObjectTypes(ObjectFactory::ModuleObjectTypeRegistry& objectTypes)
    {
        objectTypes.add(ObjectType::animal, "animal", []() -> std::unique_ptr<Object> {
            return std::make_unique<AnimalObject>();
        });
    }

    void ZooModule::registerScriptBindings([[maybe_unused]] Scripting::ScriptEntityBindingRegistry& bindings)
    {
#ifdef ENABLE_SCRIPTING
        bindings.add(GetAnimalScriptBinding());
#endif
    }

    void ZooModule::registerAttractions(Sim::AttractionRegistry& attractions)
    {
        attractions.add(_attractions);
    }

    Sim::AttractionContribution ZooModule::attractionContribution(const GameState_t& gameState) const
    {
        return _attractions.contribution(gameState);
    }

    void ZooModule::onReset(GameState_t&)
    {
    }

    void ZooModule::readWriteChunk(OrcaStream& os, GameState_t& gameState)
    {
        ReadWriteZooParkChunk(os, GetZooState(gameState), gameState);
    }

    void ZooModule::onPostLoad(GameState_t& gameState)
    {
        RecomputeEnclosures(gameState, _speciesLookup);
    }
} // namespace OpenRCT2::Zoo
