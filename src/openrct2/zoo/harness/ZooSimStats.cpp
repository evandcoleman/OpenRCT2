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
#include "../../object/ObjectList.h"
#include "../../object/ObjectManager.h"
#include "../../scenario/Scenario.h"
#include "../../sim/SimModule.h"
#include "../ZooState.h"
#include "../care/WaterSupply.h"
#include "../entity/Animal.h"
#include "../lifecycle/Lifecycle.h"
#include "../presentation/EnclosureSummary.h"
#include "../research/AnimalResearch.h"
#include "../scenario/ZooObjectives.h"
#include "../welfare/DungLevel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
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
                case StaffType::vet:
                    return "vet";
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

        bool HasLifecycle(const Animal& animal)
        {
            const auto* species = Species(animal.speciesIndex);
            return species != nullptr && species->getSpecies().lifecycle.has_value() && animal.lifespanDays > 0;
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
                const bool hasLifecycle = HasLifecycle(*animal);
                rows.push_back({ animal->id.ToUnderlying(), SpeciesName(animal->speciesIndex),
                                 animal->enclosure.IsNull() ? std::nullopt : std::optional{ animal->enclosure.ToUnderlying() },
                                 std::string(AnimalStateName(animal->state)), animal->fullness, animal->welfare,
                                 animal->needs(), animal->welfareBreakdown(), ThoughtNames(*animal),
                                 hasLifecycle ? std::optional{ std::string(AnimalSexName(animal->sex)) } : std::nullopt,
                                 hasLifecycle ? std::optional{ animal->ageDays } : std::nullopt,
                                 std::string(LifeStageName(animal->lifeStage(Species(animal->speciesIndex)))),
                                 animal->isPregnant() ? std::optional{ animal->pregnancyDays } : std::nullopt,
                                 std::string(AnimalConditionName(animal->condition)), animal->escapedDays,
                                 animal->carerId.IsNull() ? std::nullopt : std::optional{ animal->carerId.ToUnderlying() } });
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

        // Guests in the park whose favourite species is one of `residents` (D-1505).
        uint32_t CountFavouring(GameState_t& gameState, const std::set<ObjectEntryIndex>& residents)
        {
            const auto& records = GetZooState(gameState).viewHistory.records();
            return static_cast<uint32_t>(std::count_if(records.begin(), records.end(), [&residents](const auto& entry) {
                return residents.contains(entry.second.favouriteSpecies);
            }));
        }

        // The pen's troughs' water, in (x, y, z) order (ZooState keeps them sorted).
        std::vector<uint16_t> TroughLevelsIn(GameState_t& gameState, EnclosureId enclosure)
        {
            const auto& zoo = GetZooState(gameState);
            std::vector<uint16_t> levels;
            for (const auto& trough : zoo.troughLevels)
            {
                if (zoo.enclosures.findByTile(trough.tile) == enclosure)
                    levels.push_back(trough.level);
            }
            return levels;
        }

        std::vector<ZooSimEnclosureRow> CaptureEnclosures(GameState_t& gameState)
        {
            std::vector<ZooSimEnclosureRow> rows;
            const auto dung = CountDungByEnclosure(GetZooState(gameState).enclosures);
            for (const auto& enclosure : GetZooState(gameState).enclosures.all())
            {
                uint32_t animals = 0;
                uint32_t welfareSum = 0;
                std::set<ObjectEntryIndex> residents;
                for (const auto* animal : EntityList<Animal>())
                {
                    if (animal->enclosure != enclosure.id)
                        continue;
                    animals++;
                    welfareSum += animal->welfare;
                    residents.insert(animal->speciesIndex);
                }
                const auto& stats = enclosure.stats;
                const auto summary = SummariseEnclosure(gameState, enclosure.id);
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
                                 DungIn(dung, enclosure.id),
                                 stats.goalsChosen,
                                 stats.goalArrivals,
                                 CountFavouring(gameState, residents),
                                 summary ? summary->capacity : 0u,
                                 summary ? summary->juveniles : 0u,
                                 enclosure.breedingAllowed,
                                 TroughLevelsIn(gameState, enclosure.id) });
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

        // Expenditure is stored negative, income positive; over the table's months.
        money64 ExpenditureTotal(const GameState_t& gameState, ExpenditureType type)
        {
            money64 total = 0;
            for (const auto& month : gameState.park.expenditureTable)
                total += month[EnumValue(type)];
            return total;
        }

        // What the zoo adds to the park rating, clamped as CalculateParkRating clamps it (D-1506).
        int32_t ZooRatingPoints(const GameState_t& gameState)
        {
            const auto points = GetContext()->GetSimModules().attractionContribution(gameState).ratingPoints;
            return std::clamp(points, -Sim::kMaxModuleRatingPoints, Sim::kMaxModuleRatingPoints);
        }

        // Per mille towards the scenario's zoo objective from the animals now; nullopt for any other objective.
        std::optional<uint32_t> ObjectiveProgressNow(const GameState_t& gameState)
        {
            const auto spec = ZooObjectiveFromObjective(gameState.scenarioOptions.objective);
            if (!spec)
                return std::nullopt;
            return ZooObjectiveProgress(*spec, CollectZooObjectiveFacts(gameState));
        }

        ZooSimObjective CaptureObjective(const GameState_t& gameState)
        {
            constexpr uint32_t kMet = 1000;
            const auto& objective = gameState.scenarioOptions.objective;
            ZooSimObjective out;
            out.type = static_cast<uint8_t>(objective.Type);
            if (const auto spec = ZooObjectiveFromObjective(objective))
                out.kind = std::string(ZooObjectiveKindName(spec->kind));
            out.status = std::string(ZooSimObjectiveStatus(gameState));
            out.progress = ObjectiveProgressNow(gameState);
            if (out.progress && out.status == "success")
                out.progress = kMet;
            return out;
        }

        std::vector<ZooSimAwardRow> CaptureAwards(const GameState_t& gameState)
        {
            std::vector<ZooSimAwardRow> out;
            for (const auto& award : gameState.park.currentAwards)
                out.push_back({ static_cast<uint16_t>(award.type), award.time });
            return out;
        }

        std::vector<uint16_t> ActiveAwardTypes(const GameState_t& gameState)
        {
            std::vector<uint16_t> out;
            for (const auto& award : gameState.park.currentAwards)
                out.push_back(static_cast<uint16_t>(award.type));
            return out;
        }

        ZooSimResearch CaptureResearch(const GameState_t& gameState)
        {
            ZooSimResearch out;
            const auto count = getObjectEntryGroupCount(ObjectType::animal);
            for (size_t i = 0; i < count; i++)
            {
                const auto index = static_cast<ObjectEntryIndex>(i);
                const auto* species = Species(index);
                if (species == nullptr)
                    continue;
                auto& list = IsSpeciesResearched(gameState, index) ? out.inventedAnimals : out.uninventedAnimals;
                list.emplace_back(species->GetIdentifier());
            }
            std::sort(out.inventedAnimals.begin(), out.inventedAnimals.end());
            std::sort(out.uninventedAnimals.begin(), out.uninventedAnimals.end());
            return out;
        }
    } // namespace

    std::string_view ZooSimObjectiveStatus(const GameState_t& gameState)
    {
        const auto value = gameState.scenarioCompletedCompanyValue;
        if (value == kMoney64Undefined)
            return "undecided";
        return value == kCompanyValueOnFailedObjective ? "failure" : "success";
    }

    namespace
    {
        uint32_t CountEmptyTroughs(const std::vector<TroughLevel>& troughs)
        {
            return static_cast<uint32_t>(
                std::count_if(troughs.begin(), troughs.end(), [](const TroughLevel& trough) { return trough.level == 0; }));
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
        const auto& totals = GetZooState(gameState).lifecycleTotals;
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
                               -ExpenditureTotal(gameState, ExpenditureType::animalFeed),
                               GetZooState(gameState).guestsScared,
                               ExpenditureTotal(gameState, ExpenditureType::donations),
                               ZooRatingPoints(gameState),
                               static_cast<uint32_t>(GetZooState(gameState).attractionGoals.entries().size()),
                               CaptureObjective(gameState),
                               CaptureAwards(gameState),
                               CaptureResearch(gameState),
                               totals.births,
                               totals.deaths,
                               totals.sales,
                               GetZooState(gameState).careTotals };
    }

    ZooSimDaySample CaptureZooSimDaySample(GameState_t& gameState, uint32_t day)
    {
        std::optional<uint8_t> minFullness;
        std::optional<uint8_t> minWelfare;
        uint64_t welfareSum = 0;
        std::array<uint64_t, kAnimalNeedCount> needSums{};
        uint32_t animals = 0;
        uint32_t unhoused = 0;
        uint32_t juveniles = 0;
        uint32_t pregnant = 0;
        uint32_t ill = 0;
        uint32_t injured = 0;
        for (const auto* animal : EntityList<Animal>())
        {
            ill += animal->condition == AnimalCondition::ill ? 1 : 0;
            injured += animal->condition == AnimalCondition::injured ? 1 : 0;
            juveniles += animal->lifeStage(Species(animal->speciesIndex)) == LifeStage::juvenile ? 1 : 0;
            pregnant += animal->isPregnant() ? 1 : 0;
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
        const auto& totals = GetZooState(gameState).lifecycleTotals;
        return ZooSimDaySample{ day,        park.numGuestsInPark, AverageHappiness(), park.cash,
                                park.rating, minFullness,          views,              minWelfare,
                                avgWelfare,  std::move(avgNeeds),  unhoused,           GetZooState(gameState).guestsScared,
                                ExpenditureTotal(gameState, ExpenditureType::donations),
                                ZooRatingPoints(gameState),
                                std::string(ZooSimObjectiveStatus(gameState)),
                                ActiveAwardTypes(gameState),
                                animals,
                                juveniles,
                                pregnant,
                                totals.births,
                                totals.deaths,
                                ill,
                                injured,
                                CountEmptyTroughs(GetZooState(gameState).troughLevels),
                                ObjectiveProgressNow(gameState) };
    }
} // namespace OpenRCT2::Zoo
