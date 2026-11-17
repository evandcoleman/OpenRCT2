/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooSimStats.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Guest.h"
#include "../../entity/Staff.h"
#include "../../management/Finance.h"
#include "../../object/ObjectManager.h"
#include "../ZooState.h"
#include "../entity/Animal.h"
#include "../welfare/DungLevel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Date::GetMonth counts from March (0); the stats report calendar months.
        constexpr int32_t kFirstCalendarMonth = 3;

        std::string_view StaffTypeName(StaffType type)
        {
            switch (type)
            {
                case StaffType::handyman:
                    return "handyman";
                case StaffType::mechanic:
                    return "mechanic";
                case StaffType::security:
                    return "security";
                case StaffType::entertainer:
                    return "entertainer";
                case StaffType::zookeeper:
                    return "zookeeper";
                case StaffType::count:
                    break;
            }
            return "unknown";
        }

        const AnimalObject* Species(ObjectEntryIndex index)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        }

        std::string SpeciesName(ObjectEntryIndex index)
        {
            const auto* object = Species(index);
            return object == nullptr ? std::string("unknown") : std::string(object->GetIdentifier());
        }

        std::vector<std::string> ThoughtNames(const Animal& animal)
        {
            std::vector<std::string> names;
            for (const auto thought : animal.thoughts(Species(animal.speciesIndex)))
                names.emplace_back(AnimalThoughtName(thought));
            return names;
        }

        // Mean happiness of the guests inside the park (0 with none), rounded.
        double AverageHappiness()
        {
            uint64_t sum = 0;
            uint32_t count = 0;
            for (const auto* guest : EntityList<Guest>())
            {
                if (guest->outsideOfPark)
                    continue;
                sum += guest->happiness;
                count++;
            }
            return count == 0 ? 0.0 : RoundStat(static_cast<double>(sum) / count);
        }

        std::vector<ZooSimAnimalRow> CaptureAnimals()
        {
            std::vector<ZooSimAnimalRow> rows;
            for (const auto* animal : EntityList<Animal>())
            {
                rows.push_back({ animal->id.ToUnderlying(), SpeciesName(animal->speciesIndex),
                                 animal->enclosure.IsNull() ? std::nullopt : std::optional{ animal->enclosure.ToUnderlying() },
                                 std::string(AnimalStateName(animal->state)), animal->fullness, animal->welfare,
                                 animal->needs(), animal->welfareBreakdown(), ThoughtNames(*animal) });
            }
            return rows;
        }

        std::vector<ZooSimSpeciesHabitatRow> CaptureSpeciesHabitat(GameState_t& gameState, EnclosureId enclosure)
        {
            std::vector<ZooSimSpeciesHabitatRow> rows;
            const auto& zoo = GetZooState(gameState);
            auto& objects = GetContext()->GetObjectManager();
            for (const auto& count : CountAnimalsBySpecies())
            {
                if (count.enclosure != enclosure)
                    continue;
                const auto* object = objects.GetLoadedObject<AnimalObject>(count.species);
                const auto* targets = zoo.findWelfareTargets(enclosure, count.species);
                const auto score = targets != nullptr ? targets->habitat : HabitatScore{};
                rows.push_back({ object != nullptr ? std::string(object->GetIdentifier()) : std::string{}, count.animals,
                                 score.overall, score.surface, score.foliage, score.water,
                                 targets != nullptr ? targets->social : uint8_t{} });
            }
            return rows;
        }

        std::vector<ZooSimEnclosureRow> CaptureEnclosures(GameState_t& gameState)
        {
            std::vector<ZooSimEnclosureRow> rows;
            const auto dung = CountDungByEnclosure(GetZooState(gameState).enclosures);
            for (const auto& enclosure : GetZooState(gameState).enclosures.all())
            {
                uint32_t animals = 0;
                uint32_t welfareSum = 0;
                for (const auto* animal : EntityList<Animal>())
                {
                    if (animal->enclosure != enclosure.id)
                        continue;
                    animals++;
                    welfareSum += animal->welfare;
                }
                const auto& stats = enclosure.stats;
                const auto* habitat = GetZooState(gameState).findHabitat(enclosure.id);
                const auto tiles = static_cast<uint32_t>(enclosure.tiles.size());
                rows.push_back({ enclosure.id.ToUnderlying(), tiles, animals, enclosure.foodStock, stats.views,
                                 stats.views == 0 ? 0.0 : RoundStat(static_cast<double>(stats.satisfactionSum) / stats.views),
                                 animals == 0 ? 0.0 : RoundStat(static_cast<double>(welfareSum) / animals),
                                 habitat != nullptr ? habitat->waterTiles : uint16_t{},
                                 habitat != nullptr ? habitat->troughs : uint16_t{},
                                 habitat != nullptr ? habitat->enrichmentItems : uint16_t{},
                                 animals == 0 ? 0.0 : RoundStat(static_cast<double>(tiles) / animals),
                                 habitat != nullptr ? habitat->foliageTiles : uint16_t{},
                                 CaptureSpeciesHabitat(gameState, enclosure.id),
                                 DungIn(dung, enclosure.id) });
            }
            return rows;
        }

        std::vector<ZooSimStaffRow> CaptureStaff()
        {
            std::vector<ZooSimStaffRow> rows;
            for (const auto* staff : EntityList<Staff>())
            {
                const bool isKeeper = staff->assignedStaffType == StaffType::zookeeper;
                rows.push_back({ staff->id.ToUnderlying(), std::string(StaffTypeName(staff->assignedStaffType)),
                                 isKeeper ? std::optional{ staff->staffAnimalsFed } : std::nullopt });
            }
            return rows;
        }

        // Expenditure is stored negative; the stats report what was spent.
        money64 AnimalFeedSpent(const GameState_t& gameState)
        {
            money64 total = 0;
            for (const auto& month : gameState.park.expenditureTable)
                total -= month[EnumValue(ExpenditureType::animalFeed)];
            return total;
        }
    } // namespace

    double RoundStat(double value)
    {
        return std::round(value * 100.0) / 100.0;
    }

    ZooSimSnapshot CaptureZooSimSnapshot(GameState_t& gameState)
    {
        const auto& date = gameState.date;
        const auto& park = gameState.park;
        return ZooSimSnapshot{ date.GetYear() + 1,
                               date.GetMonth() + kFirstCalendarMonth,
                               date.GetDay() + 1,
                               park.numGuestsInPark,
                               AverageHappiness(),
                               park.cash,
                               park.rating,
                               CaptureAnimals(),
                               CaptureEnclosures(gameState),
                               CaptureStaff(),
                               AnimalFeedSpent(gameState),
                               GetZooState(gameState).guestsScared };
    }

    ZooSimDaySample CaptureZooSimDaySample(GameState_t& gameState, uint32_t day)
    {
        std::optional<uint8_t> minFullness;
        std::optional<uint8_t> minWelfare;
        uint64_t welfareSum = 0;
        std::array<uint64_t, kAnimalNeedCount> needSums{};
        uint32_t animals = 0;
        uint32_t unhoused = 0;
        for (const auto* animal : EntityList<Animal>())
        {
            minFullness = std::min<uint8_t>(minFullness.value_or(Animal::kMaxNeed), animal->fullness);
            minWelfare = std::min<uint8_t>(minWelfare.value_or(Animal::kMaxNeed), animal->welfare);
            welfareSum += animal->welfare;
            const auto needs = animal->needs();
            for (size_t i = 0; i < kAnimalNeedCount; i++)
                needSums[i] += needs.get(static_cast<AnimalNeed>(i));
            animals++;
            unhoused += animal->isHoused() ? 0 : 1;
        }
        std::optional<double> avgWelfare;
        std::vector<double> avgNeeds;
        if (animals > 0)
        {
            avgWelfare = RoundStat(static_cast<double>(welfareSum) / animals);
            for (const auto sum : needSums)
                avgNeeds.push_back(RoundStat(static_cast<double>(sum) / animals));
        }

        uint32_t views = 0;
        for (const auto& enclosure : GetZooState(gameState).enclosures.all())
            views += enclosure.stats.views;

        const auto& park = gameState.park;
        return ZooSimDaySample{ day,        park.numGuestsInPark, AverageHappiness(), park.cash,
                                park.rating, minFullness,          views,              minWelfare,
                                avgWelfare,  std::move(avgNeeds),  unhoused,           GetZooState(gameState).guestsScared };
    }
} // namespace OpenRCT2::Zoo
