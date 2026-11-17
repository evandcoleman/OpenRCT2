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
#include "../entity/Animal.h"

#include <algorithm>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr uint8_t kMaxKind = static_cast<uint8_t>(ZooObjectiveKind::avgWelfareBy);
        constexpr uint32_t kMaxWelfare = 255;
        constexpr uint32_t kPercent = 100;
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

    ZooObjectiveFacts CollectZooObjectiveFacts(const GameState_t&)
    {
        ZooObjectiveFacts facts;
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
            case ZooObjectiveKind::none:
            default:
                return false;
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
            case ZooObjectiveKind::none:
            default:
                return false;
        }
    }
} // namespace OpenRCT2::Zoo
