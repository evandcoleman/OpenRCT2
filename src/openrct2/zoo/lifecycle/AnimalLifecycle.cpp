/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalLifecycle.h"

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/EntityRegistry.h"
#include "../../localisation/Formatter.h"
#include "../../localisation/StringIds.h"
#include "../../management/NewsItem.h"
#include "../../scenario/Scenario.h"
#include "../ZooState.h"
#include "../entity/Animal.h"

#include <algorithm>
#include <map>
#include <utility>

namespace OpenRCT2::Zoo
{
    namespace
    {
        const LifecycleParams* LifecycleOf(const SpeciesLookup& speciesLookup, ObjectEntryIndex species)
        {
            const auto* object = speciesLookup(species);
            if (object == nullptr || !object->getSpecies().lifecycle.has_value())
                return nullptr;
            return &*object->getSpecies().lifecycle;
        }

        void ClampToSpecies(Animal& animal, const LifecycleParams& params)
        {
            if (animal.sex != AnimalSex::female)
                animal.litter = 0;
            animal.litter = std::min(animal.litter, params.litterMax);
            animal.pregnancyDays = animal.litter > 0 ? std::min(animal.pregnancyDays, params.gestationDays) : uint16_t{ 0 };
            animal.breedCooldownDays = std::min(animal.breedCooldownDays, params.breedingIntervalDays);
        }
    } // namespace

    void SanitiseLifecycleOnLoad(GameState_t&, const SpeciesLookup& speciesLookup, bool legacyPark)
    {
        // Ordered keys: the sex each legacy animal gets depends only on list order (no unordered iteration).
        std::map<std::pair<EnclosureId, ObjectEntryIndex>, uint32_t> legacyCounts;
        for (auto* animal : EntityList<Animal>())
        {
            const auto* params = LifecycleOf(speciesLookup, animal->speciesIndex);
            if (params == nullptr)
            {
                animal->clearLifecycle();
                continue;
            }
            if (animal->sex >= AnimalSex::count)
                animal->sex = AnimalSex::female;
            if (!legacyPark)
            {
                ClampToSpecies(*animal, *params);
                continue;
            }
            auto& placed = legacyCounts[{ animal->enclosure, animal->speciesIndex }];
            animal->clearLifecycle();
            animal->sex = placed % 2 == 0 ? AnimalSex::female : AnimalSex::male;
            animal->ageDays = params->maturityDays;
            animal->lifespanDays = PlacedLifespan(*params, animal->id.ToUnderlying());
            placed++;
        }
    }

    AnimalSex SexForNewcomer(EnclosureId pen, ObjectEntryIndex species)
    {
        uint32_t females = 0;
        uint32_t males = 0;
        for (const auto* animal : EntityList<Animal>())
        {
            if (animal->enclosure != pen || animal->speciesIndex != species || animal->lifespanDays == 0)
                continue;
            (animal->sex == AnimalSex::male ? males : females)++;
        }
        return PlacementSex(females, males);
    }

    void GiveYoungAdultLifecycle(Animal& animal, const std::optional<LifecycleParams>& lifecycle, AnimalSex sex)
    {
        animal.clearLifecycle();
        animal.sex = sex;
        if (!lifecycle.has_value())
            return;
        animal.ageDays = lifecycle->maturityDays;
        animal.lifespanDays = PlacedLifespan(*lifecycle, animal.id.ToUnderlying());
    }

    namespace
    {
        LifeRecord RecordOf(const Animal& animal)
        {
            LifeRecord record;
            record.pen = animal.isHoused() ? animal.enclosure : EnclosureId::GetNull();
            record.species = animal.speciesIndex;
            record.sex = animal.sex;
            record.ageDays = animal.ageDays;
            record.lifespanDays = animal.lifespanDays;
            record.pregnancyDays = animal.pregnancyDays;
            record.cooldownDays = animal.breedCooldownDays;
            record.litter = animal.litter;
            record.welfare = animal.welfare;
            return record;
        }

        void WriteBack(Animal& animal, const LifeRecord& record)
        {
            animal.sex = record.sex;
            animal.ageDays = record.ageDays;
            animal.lifespanDays = record.lifespanDays;
            animal.pregnancyDays = record.pregnancyDays;
            animal.breedCooldownDays = record.cooldownDays;
            animal.litter = record.litter;
        }

        void AnnounceBirth(GameState_t& gameState, const AnimalObject* species, uint16_t young)
        {
            if (species == nullptr || species->getNameStringId() == kStringIdNone)
                return;
            Formatter ft;
            ft.Add<StringId>(species->getNameStringId());
            ft.Add<uint16_t>(young);
            gameState.park.newsItems.addItemToQueue(News::ItemType::blank, STR_ZOO_NEWS_ANIMALS_BORN, 0, ft);
        }

        // The young of one litter, where their mother stands. Returns how many were spawned.
        uint16_t Deliver(GameState_t& gameState, const Animal& mother, const std::vector<LifeRecord>& young)
        {
            uint16_t born = 0;
            for (const auto& record : young)
            {
                auto* baby = Animal::createNewborn(gameState, mother);
                if (baby == nullptr)
                    break;
                WriteBack(*baby, record);
                born++;
            }
            return born;
        }

        void AnnounceDeath(GameState_t& gameState, const AnimalObject* species, StringId news)
        {
            if (species == nullptr || species->getNameStringId() == kStringIdNone)
                return;
            Formatter ft;
            ft.Add<StringId>(species->getNameStringId());
            gameState.park.newsItems.addItemToQueue(News::ItemType::blank, news, 0, ft);
        }
    } // namespace

    void RemoveAnimalWithNews(GameState_t& gameState, Animal& animal, const AnimalObject* species, StringId news)
    {
        AnnounceDeath(gameState, species, news);
        animal.remove(gameState);
    }

    void RemoveDeadAnimal(GameState_t& gameState, Animal& animal, const AnimalObject* species, StringId news)
    {
        RemoveAnimalWithNews(gameState, animal, species, news);
        GetZooState(gameState).lifecycleTotals.deaths++;
    }

    LifecycleDayResult RunLifecycleDay(
        GameState_t& gameState, const SpeciesLookup& speciesLookup, const PopulationLimits& limits, bool breedingEnabled)
    {
        auto& zoo = GetZooState(gameState);
        std::vector<Animal*> animals;
        std::vector<LifeRecord> records;
        for (auto* animal : EntityList<Animal>())
        {
            const auto* params = LifecycleOf(speciesLookup, animal->speciesIndex);
            if (params != nullptr && animal->lifespanDays == 0)
                GiveYoungAdultLifecycle(*animal, *params, SexForNewcomer(animal->enclosure, animal->speciesIndex));
            animals.push_back(animal);
            records.push_back(RecordOf(*animal));
        }
        if (animals.empty())
            return {};

        std::vector<PenFacts> pens;
        for (const auto& enclosure : zoo.enclosures.all())
        {
            pens.push_back({ enclosure.id, static_cast<uint32_t>(enclosure.tiles.size()),
                             breedingEnabled && enclosure.breedingAllowed });
        }
        const SpeciesLifeLookup lifeLookup = [&speciesLookup](ObjectEntryIndex index) {
            const auto* species = speciesLookup(index);
            if (species == nullptr)
                return SpeciesLife{};
            const auto& data = species->getSpecies();
            return SpeciesLife{ data.lifecycle.has_value() ? &*data.lifecycle : nullptr, data.spacePerAnimal };
        };
        PopulationCounts counts;
        counts.parkAnimals = gameState.entities.getEntityListCount(EntityType::animal);
        counts.freeEntities = gameState.entities.getNumFreeEntities();
        counts.limits = limits;
        const LifecycleRng rng = [](uint32_t max) { return max == 0 ? 0u : ScenarioRandMax(max); };

        const auto day = AdvanceLifecycleDay(records, pens, lifeLookup, counts, rng);
        for (size_t i = 0; i < animals.size(); i++)
            WriteBack(*animals[i], day.records[i]);

        LifecycleDayResult result;
        result.conceptions = day.conceptions;
        // The dead first (no mother among them gives birth), then each litter in mother order.
        for (const auto index : day.deaths)
        {
            auto* animal = animals[index];
            RemoveDeadAnimal(gameState, *animal, speciesLookup(animal->speciesIndex), STR_ZOO_NEWS_ANIMAL_DIED);
            result.deaths++;
        }
        for (const auto& birth : day.births)
        {
            const auto born = Deliver(gameState, *animals[birth.mother], birth.young);
            if (born > 0)
                AnnounceBirth(gameState, speciesLookup(animals[birth.mother]->speciesIndex), born);
            result.births += born;
        }
        zoo.lifecycleTotals.births += result.births;
        return result;
    }
} // namespace OpenRCT2::Zoo
