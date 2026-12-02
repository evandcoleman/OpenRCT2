/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "HouseResearchGate.h"

#include "../../GameState.h"
#include "../../object/ObjectList.h"
#include "../../object/ObjectManager.h"
#include "../../ride/Ride.h"
#include "../../ride/RideData.h"
#include "../../ride/RideManager.hpp"
#include "../object/AnimalObject.h"
#include "../aquarium/AquariumRide.h"

#include <algorithm>
#include <map>
#include <set>

namespace OpenRCT2::Zoo
{
    namespace
    {
        bool IsAnimal(const ResearchItem& item)
        {
            return item.type == Research::EntryType::animal;
        }

        using SpeciesTraits = std::map<ObjectEntryIndex, DisplaySpeciesTraits>;

        SpeciesTraits TraitsOf(const std::vector<GateSpecies>& species)
        {
            SpeciesTraits traits;
            for (const auto& entry : species)
                traits.emplace(entry.entry, entry.traits);
            return traits;
        }

        bool Holds(const GateHouse& house, const SpeciesTraits& traits, const ResearchItem& item)
        {
            if (!IsAnimal(item))
                return false;
            const auto found = traits.find(item.entryIndex);
            return found != traits.end() && HouseHolds(house.theme, found->second);
        }

        std::optional<size_t> FirstHeld(const GateHouse& house, const SpeciesTraits& traits, const std::vector<ResearchItem>& list)
        {
            const auto it = std::ranges::find_if(list, [&](const ResearchItem& item) { return Holds(house, traits, item); });
            if (it == list.end())
                return std::nullopt;
            return static_cast<size_t>(it - list.begin());
        }

        // The research list with each building ahead of the first species it holds (houses with the same first species
        // keep their input order).
        std::vector<ResearchItem> WithBuildings(
            const std::vector<ResearchItem>& research, const std::vector<std::pair<size_t, const GateHouse*>>& placed)
        {
            std::vector<ResearchItem> out;
            for (size_t i = 0; i < research.size(); i++)
            {
                for (const auto& [position, house] : placed)
                    if (position == i)
                        out.push_back(house->item);
                out.push_back(research[i]);
            }
            return out;
        }
    } // namespace

    bool HouseHolds(HouseTheme theme, const DisplaySpeciesTraits& species)
    {
        return (species.themes & HouseThemeBit(theme)) != 0 && (species.kinds & AllowedDisplayKinds(theme)) != 0;
    }

    std::optional<ResearchItem> BundledSpecies(
        HouseTheme theme, const std::vector<ResearchItem>& uninvented, const TankSpeciesLookup& traits)
    {
        const auto it = std::ranges::find_if(uninvented, [&](const ResearchItem& item) {
            if (!IsAnimal(item))
                return false;
            const auto* species = traits(item.entryIndex);
            return species != nullptr && HouseHolds(theme, *species);
        });
        if (it == uninvented.end())
            return std::nullopt;
        return *it;
    }

    HouseGatePlan PlanHouseResearch(const HouseGateInput& input)
    {
        const auto traits = TraitsOf(input.species);
        std::set<ObjectEntryIndex> researched; // species still waiting in the list
        for (const auto& item : input.research)
            if (IsAnimal(item) && traits.count(item.entryIndex) != 0)
                researched.insert(item.entryIndex);

        HouseGatePlan plan;
        std::vector<GateHouse> researchedHouses;
        std::vector<std::pair<size_t, const GateHouse*>> placed;
        for (const auto& house : input.houses)
        {
            const bool holdsAvailable = std::ranges::any_of(input.species, [&](const GateSpecies& species) {
                return researched.count(species.entry) == 0 && HouseHolds(house.theme, species.traits);
            });
            if (house.built || holdsAvailable)
            {
                plan.invented.push_back(house.item.entryIndex);
                continue;
            }
            if (const auto first = FirstHeld(house, traits, input.research); first.has_value())
            {
                researchedHouses.push_back(house);
                continue;
            }
            plan.unload.push_back(house.item.entryIndex);
        }
        for (const auto& house : researchedHouses)
        {
            plan.researched.push_back(house.item.entryIndex);
            placed.emplace_back(*FirstHeld(house, traits, input.research), &house);
        }
        plan.research = WithBuildings(input.research, placed);

        // Rule 2 needs no move: a building goes ahead of the first species it holds, so no species it holds is ahead of
        // it, and a species of a building that is on offer from the start waits on nothing.

        // A waiting species with neither an available building nor one in the list can never be placed.
        for (const auto& species : input.species)
        {
            if (researched.count(species.entry) == 0)
                continue;
            const bool housed = std::ranges::any_of(input.houses, [&](const GateHouse& house) {
                const bool offered = std::ranges::find(plan.unload, house.item.entryIndex) == plan.unload.end();
                return offered && HouseHolds(house.theme, species.traits);
            });
            if (!housed)
                plan.stranded.push_back(species.entry);
        }
        return plan;
    }

    HouseGateInput CollectHouseGateInput(IObjectManager& objects, const GameState_t& gameState)
    {
        HouseGateInput input;
        const auto traits = TankSpeciesFrom([&objects](ObjectEntryIndex index) { return objects.GetLoadedObject<AnimalObject>(index); });
        const auto speciesCount = getObjectEntryGroupCount(ObjectType::animal);
        for (size_t i = 0; i < speciesCount; i++)
        {
            if (const auto* species = traits(static_cast<ObjectEntryIndex>(i)); species != nullptr)
                input.species.push_back({ static_cast<ObjectEntryIndex>(i), *species });
        }
        std::set<ObjectEntryIndex> built;
        for (const auto& ride : RideManager(gameState))
            built.insert(ride.subtype);
        const auto rideCount = static_cast<ObjectEntryIndex>(getObjectEntryGroupCount(ObjectType::ride));
        for (ObjectEntryIndex i = 0; i < rideCount; i++)
        {
            const auto* entry = GetRideEntryByIndex(i);
            if (entry == nullptr || entry->GetFirstNonNullRideType() != RIDE_TYPE_AQUARIUM)
                continue;
            const auto type = entry->GetFirstNonNullRideType();
            const auto theme = entry->zooHouseTheme < kHouseThemeCount ? static_cast<HouseTheme>(entry->zooHouseTheme)
                                                                         : HouseTheme::aquarium;
            input.houses.push_back(
                { ResearchItem(Research::EntryType::ride, i, type, GetRideTypeDescriptor(type).GetResearchCategory(), 0), theme,
                  built.count(i) != 0 });
        }
        const auto isHouse = [&input](const ResearchItem& item) {
            return item.type == Research::EntryType::ride
                && std::ranges::any_of(input.houses, [&item](const GateHouse& house) { return house.item.entryIndex == item.entryIndex; });
        };
        for (const auto& item : gameState.researchItemsUninvented)
            if (!isHouse(item))
                input.research.push_back(item);
        return input;
    }

    void ApplyHouseGate(IObjectManager& objects, GameState_t& gameState, const HouseGatePlan& plan)
    {
        const auto isBuilding = [&](const ResearchItem& item) {
            const auto matches = [&item](ObjectEntryIndex entry) { return item.entryIndex == entry; };
            return item.type == Research::EntryType::ride
                && (std::ranges::any_of(plan.invented, matches) || std::ranges::any_of(plan.unload, matches)
                    || std::ranges::any_of(plan.researched, matches));
        };
        std::erase_if(gameState.researchItemsInvented, isBuilding);
        gameState.researchItemsUninvented = plan.research;

        std::vector<ObjectEntryDescriptor> unloaded;
        for (const auto entry : plan.unload)
            if (const auto* object = objects.GetLoadedObject(ObjectType::ride, entry); object != nullptr)
                unloaded.push_back(object->GetDescriptor());
        if (!unloaded.empty())
            objects.UnloadObjects(unloaded);

        for (const auto entry : plan.invented)
        {
            const auto* rideEntry = GetRideEntryByIndex(entry);
            if (rideEntry == nullptr)
                continue;
            const auto type = rideEntry->GetFirstNonNullRideType();
            ResearchInsertRideEntry(type, entry, GetRideTypeDescriptor(type).GetResearchCategory(), true);
            RideTypeSetInvented(type);
            RideEntrySetInvented(entry);
        }
        ResearchUpdateUncompletedTypes();
    }
} // namespace OpenRCT2::Zoo
