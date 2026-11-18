/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooObjectives.h"

#include "../../Date.h"
#include "../../entity/EntityList.h"
#include "../../localisation/Formatter.h"
#include "../../localisation/StringIds.h"
#include "../ZooState.h"
#include "../entity/Animal.h"

#include <algorithm>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr uint8_t kMaxKind = static_cast<uint8_t>(ZooObjectiveKind::birthsBy);
        constexpr uint32_t kMaxWelfare = 255;
        constexpr uint32_t kPercent = 100;
        constexpr uint64_t kPerMille = 1000;

        // value / target per mille, capped; a target of 0 is met at once.
        uint32_t PerMille(uint64_t value, uint64_t target)
        {
            if (target == 0)
                return static_cast<uint32_t>(kPerMille);
            return static_cast<uint32_t>(std::min(kPerMille, value * kPerMille / target));
        }
    } // namespace

    std::string_view ZooObjectiveKindName(ZooObjectiveKind kind)
    {
        switch (kind)
        {
            case ZooObjectiveKind::animalsBy:
                return "animalsBy";
            case ZooObjectiveKind::speciesCount:
                return "speciesCount";
            case ZooObjectiveKind::avgWelfareBy:
                return "avgWelfareBy";
            case ZooObjectiveKind::birthsBy:
                return "birthsBy";
            case ZooObjectiveKind::none:
            default:
                return "none";
        }
    }

    Scenario::Objective MakeZooObjective(const ZooObjectiveSpec& spec)
    {
        Scenario::Objective objective{};
        objective.Type = Scenario::ObjectiveType::module;
        objective.Year = spec.year;
        objective.NumGuests = spec.target;
        objective.Currency = Scenario::Objective::packModuleCurrency(static_cast<uint8_t>(spec.kind), spec.welfare);
        return objective;
    }

    std::optional<ZooObjectiveSpec> ZooObjectiveFromObjective(const Scenario::Objective& objective)
    {
        if (objective.Type != Scenario::ObjectiveType::module)
            return std::nullopt;
        const auto kind = objective.moduleKind();
        if (kind == 0 || kind > kMaxKind)
            return std::nullopt;
        return ZooObjectiveSpec{ static_cast<ZooObjectiveKind>(kind), objective.Year, objective.NumGuests,
                                 objective.moduleArg() };
    }

    ZooObjectiveFacts CollectZooObjectiveFacts(const GameState_t& gameState)
    {
        ZooObjectiveFacts facts;
        // Read only: getOrCreate creates the state only for a park that has none, which has had no births.
        facts.births = GetZooState(const_cast<GameState_t&>(gameState)).lifecycleTotals.births;
        std::vector<ObjectEntryIndex> species;
        for (const auto* animal : EntityList<Animal>())
        {
            facts.animals++;
            if (!animal->isHoused() || animal->enclosure.IsNull())
                continue;
            facts.housedAnimals++;
            facts.welfareSum += animal->welfare;
            species.push_back(animal->speciesIndex);
        }
        std::sort(species.begin(), species.end());
        facts.speciesHoused = static_cast<uint32_t>(std::unique(species.begin(), species.end()) - species.begin());
        return facts;
    }

    bool IsZooObjectiveMet(const ZooObjectiveSpec& spec, const ZooObjectiveFacts& facts)
    {
        switch (spec.kind)
        {
            case ZooObjectiveKind::animalsBy:
                return facts.housedAnimals >= spec.target;
            case ZooObjectiveKind::speciesCount:
                return facts.speciesHoused >= spec.target;
            case ZooObjectiveKind::avgWelfareBy:
                // mean >= welfare, in integers: sum >= welfare * animals.
                return facts.housedAnimals >= spec.target && facts.animals > 0
                    && facts.welfareSum >= uint64_t{ spec.welfare } * facts.animals;
            case ZooObjectiveKind::birthsBy:
                return facts.births >= spec.target && facts.housedAnimals >= spec.welfare;
            case ZooObjectiveKind::none:
            default:
                return false;
        }
    }

    uint32_t ZooObjectiveProgress(const ZooObjectiveSpec& spec, const ZooObjectiveFacts& facts)
    {
        switch (spec.kind)
        {
            case ZooObjectiveKind::animalsBy:
                return PerMille(facts.housedAnimals, spec.target);
            case ZooObjectiveKind::speciesCount:
                return PerMille(facts.speciesHoused, spec.target);
            case ZooObjectiveKind::avgWelfareBy:
            {
                if (facts.animals == 0)
                    return 0;
                // mean / welfare = welfareSum / (welfare * animals)
                const auto welfare = PerMille(facts.welfareSum, uint64_t{ spec.welfare } * facts.animals);
                return std::min(PerMille(facts.housedAnimals, spec.target), welfare);
            }
            case ZooObjectiveKind::birthsBy:
                return std::min(PerMille(facts.births, spec.target), PerMille(facts.housedAnimals, spec.welfare));
            case ZooObjectiveKind::none:
            default:
                return 0;
        }
    }

    Scenario::ObjectiveStatus EvaluateZooObjective(
        const ZooObjectiveSpec& spec, const ZooObjectiveFacts& facts, uint32_t monthsElapsed, bool allowEarlyCompletion)
    {
        // As Objective::CheckGuestsBy: the deadline is the month after October of `year`.
        const auto deadline = uint32_t{ MONTH_COUNT } * spec.year;
        if (monthsElapsed == deadline || allowEarlyCompletion)
        {
            if (IsZooObjectiveMet(spec, facts))
                return Scenario::ObjectiveStatus::success;
            if (monthsElapsed == deadline)
                return Scenario::ObjectiveStatus::failure;
        }
        return Scenario::ObjectiveStatus::undecided;
    }

    bool FormatZooObjective(const Scenario::Objective& objective, Formatter& ft)
    {
        const auto spec = ZooObjectiveFromObjective(objective);
        if (!spec.has_value())
            return false;
        const auto deadline = static_cast<int16_t>(DateGetTotalMonths(MONTH_OCTOBER, spec->year));
        switch (spec->kind)
        {
            case ZooObjectiveKind::animalsBy:
                ft.Add<StringId>(STR_ZOO_OBJECTIVE_ANIMALS_BY);
                ft.Add<int32_t>(spec->target);
                ft.Add<int16_t>(deadline);
                return true;
            case ZooObjectiveKind::speciesCount:
                ft.Add<StringId>(STR_ZOO_OBJECTIVE_SPECIES_BY);
                ft.Add<int32_t>(spec->target);
                ft.Add<int16_t>(deadline);
                return true;
            case ZooObjectiveKind::avgWelfareBy:
                ft.Add<StringId>(STR_ZOO_OBJECTIVE_WELFARE_BY);
                ft.Add<int32_t>(spec->target);
                ft.Add<int32_t>(static_cast<int32_t>((spec->welfare * kPercent + kMaxWelfare / 2) / kMaxWelfare));
                ft.Add<int16_t>(deadline);
                return true;
            case ZooObjectiveKind::birthsBy:
                ft.Add<StringId>(STR_ZOO_OBJECTIVE_BIRTHS_BY);
                ft.Add<int32_t>(spec->target);
                ft.Add<int32_t>(spec->welfare);
                ft.Add<int16_t>(deadline);
                return true;
            case ZooObjectiveKind::none:
            default:
                return false;
        }
    }

    std::vector<Sim::ModuleObjectiveOption> ZooObjectiveOptions()
    {
        using Sim::ObjectiveArgDisplay;
        using Sim::ObjectiveField;
        constexpr int32_t kMaxAnimalsTarget = 500;
        constexpr int32_t kMaxSpeciesTarget = 32;
        constexpr int32_t kMaxYear = 25;
        constexpr int32_t kWelfareStep = 8;
        const Sim::ObjectiveArgSpec animals{
            STR_ZOO_OBJECTIVE_ARG_ANIMALS, ObjectiveField::numGuests, ObjectiveArgDisplay::count, 1, kMaxAnimalsTarget, 1
        };
        const Sim::ObjectiveArgSpec species{
            STR_ZOO_OBJECTIVE_ARG_SPECIES, ObjectiveField::numGuests, ObjectiveArgDisplay::count, 1, kMaxSpeciesTarget, 1
        };
        const Sim::ObjectiveArgSpec births{
            STR_ZOO_OBJECTIVE_ARG_BIRTHS, ObjectiveField::numGuests, ObjectiveArgDisplay::count, 1, kMaxAnimalsTarget, 1
        };
        const Sim::ObjectiveArgSpec housed{ STR_ZOO_OBJECTIVE_ARG_HOUSED, ObjectiveField::moduleArg,
                                            ObjectiveArgDisplay::count, 0, static_cast<int32_t>(kMaxWelfare), 1 };
        const Sim::ObjectiveArgSpec year{ STR_ZOO_OBJECTIVE_ARG_DATE, ObjectiveField::year, ObjectiveArgDisplay::date, 1,
                                          kMaxYear, 1 };
        const Sim::ObjectiveArgSpec welfare{ STR_ZOO_OBJECTIVE_ARG_WELFARE,
                                             ObjectiveField::moduleArg,
                                             ObjectiveArgDisplay::percentOfUnit8,
                                             0,
                                             static_cast<int32_t>(kMaxWelfare),
                                             kWelfareStep };
        return {
            { STR_ZOO_OBJECTIVE_DROPDOWN_ANIMALS_BY, MakeZooObjective({ ZooObjectiveKind::animalsBy, 2, 10, 0 }),
              { animals, year } },
            { STR_ZOO_OBJECTIVE_DROPDOWN_SPECIES_BY, MakeZooObjective({ ZooObjectiveKind::speciesCount, 2, 3, 0 }),
              { species, year } },
            { STR_ZOO_OBJECTIVE_DROPDOWN_WELFARE_BY, MakeZooObjective({ ZooObjectiveKind::avgWelfareBy, 3, 10, 160 }),
              { animals, year, welfare } },
            { STR_ZOO_OBJECTIVE_DROPDOWN_BIRTHS_BY, MakeZooObjective({ ZooObjectiveKind::birthsBy, 3, 10, 10 }),
              { births, year, housed } },
        };
    }
} // namespace OpenRCT2::Zoo
