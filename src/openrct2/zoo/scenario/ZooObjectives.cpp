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
        constexpr int kBirthsKindShift = 16;
        constexpr uint32_t kPercent = 100;
        constexpr uint64_t kPerMille = 1000;

        // value / target per mille, capped; a target of 0 is met at once.
        uint32_t PerMille(uint64_t value, uint64_t target)
        {
            if (target == 0)
                return static_cast<uint32_t>(kPerMille);
            return static_cast<uint32_t>(std::min(kPerMille, value * kPerMille / target));
        }

        StringId SpeciesObjectiveText(std::optional<ExhibitKind> requiredKind)
        {
            if (requiredKind == ExhibitKind::aviary)
                return STR_ZOO_OBJECTIVE_SPECIES_AVIARY_BY;
            if (requiredKind == ExhibitKind::tank)
                return STR_ZOO_OBJECTIVE_SPECIES_AQUARIUM_BY;
            return STR_ZOO_OBJECTIVE_SPECIES_BY;
        }

        // Species housed in the kind of exhibit the objective asks for; with none asked for, enough to count as one.
        uint32_t SpeciesInRequiredKind(const ZooObjectiveSpec& spec, const ZooObjectiveFacts& facts)
        {
            return spec.requiredKind.has_value() ? facts.speciesInKind[static_cast<size_t>(*spec.requiredKind)] : 1;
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
        const auto kindByte = spec.requiredKind.has_value() ? static_cast<uint8_t>(static_cast<uint8_t>(*spec.requiredKind) + 1)
                                                            : uint8_t{ 0 };
        // speciesCount keeps the required kind in the argument byte; birthsBy's argument is its housed floor, so its
        // kind rides in the next byte (D-3455).
        const auto argument = spec.kind == ZooObjectiveKind::speciesCount ? kindByte : spec.welfare;
        objective.Currency = Scenario::Objective::packModuleCurrency(static_cast<uint8_t>(spec.kind), argument);
        if (spec.kind == ZooObjectiveKind::birthsBy)
            objective.Currency |= static_cast<money64>(kindByte) << kBirthsKindShift;
        return objective;
    }

    std::optional<ZooObjectiveSpec> ZooObjectiveFromObjective(const Scenario::Objective& objective)
    {
        if (objective.Type != Scenario::ObjectiveType::module)
            return std::nullopt;
        const auto kind = objective.moduleKind();
        if (kind == 0 || kind > kMaxKind)
            return std::nullopt;
        ZooObjectiveSpec spec{ static_cast<ZooObjectiveKind>(kind), objective.Year, objective.NumGuests,
                               objective.moduleArg() };
        // The required kind is stored + 1; a byte that names no kind asks for none.
        const auto kindFrom = [&spec](uint8_t byte) {
            if (byte >= 1 && byte <= static_cast<uint8_t>(ExhibitKind::count))
                spec.requiredKind = static_cast<ExhibitKind>(byte - 1);
        };
        if (spec.kind == ZooObjectiveKind::speciesCount)
        {
            const auto argument = spec.welfare;
            spec.welfare = 0;
            kindFrom(argument);
        }
        else if (spec.kind == ZooObjectiveKind::birthsBy)
        {
            kindFrom(static_cast<uint8_t>((objective.Currency >> kBirthsKindShift) & 0xFF));
        }
        return spec;
    }

    ZooObjectiveFacts CollectZooObjectiveFacts(const GameState_t& gameState)
    {
        ZooObjectiveFacts facts;
        // Read only: getOrCreate creates the state only for a park that has none, which has had no births.
        facts.births = GetZooState(const_cast<GameState_t&>(gameState)).lifecycleTotals.births;
        std::vector<ObjectEntryIndex> species;
        std::array<std::vector<ObjectEntryIndex>, static_cast<size_t>(ExhibitKind::count)> speciesInKind;
        const auto& enclosures = GetZooState(const_cast<GameState_t&>(gameState)).enclosures;
        for (const auto* animal : EntityList<Animal>())
        {
            facts.animals++;
            if (!animal->isHoused() || animal->enclosure.IsNull())
                continue;
            facts.housedAnimals++;
            facts.welfareSum += animal->welfare;
            species.push_back(animal->speciesIndex);
            if (const auto* home = enclosures.get(animal->enclosure); home != nullptr)
                speciesInKind[static_cast<size_t>(home->kind)].push_back(animal->speciesIndex);
        }
        // M24 (D-3416): a species stocked in an aquarium tank counts as housed, in a tank; its fish are not animals.
        for (const auto& aquarium : GetZooState(const_cast<GameState_t&>(gameState)).aquariums.aquariums)
        {
            for (const auto& tank : aquarium.tanks)
            {
                for (const auto& row : tank.stock)
                {
                    species.push_back(row.species);
                    speciesInKind[static_cast<size_t>(ExhibitKind::tank)].push_back(row.species);
                }
            }
        }
        for (size_t kind = 0; kind < speciesInKind.size(); kind++)
        {
            auto& list = speciesInKind[kind];
            std::sort(list.begin(), list.end());
            facts.speciesInKind[kind] = static_cast<uint32_t>(std::unique(list.begin(), list.end()) - list.begin());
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
                return facts.speciesHoused >= spec.target && SpeciesInRequiredKind(spec, facts) >= 1;
            case ZooObjectiveKind::avgWelfareBy:
                // mean >= welfare, in integers: sum >= welfare * animals.
                return facts.housedAnimals >= spec.target && facts.animals > 0
                    && facts.welfareSum >= uint64_t{ spec.welfare } * facts.animals;
            case ZooObjectiveKind::birthsBy:
                return facts.births >= spec.target && facts.housedAnimals >= spec.welfare
                    && SpeciesInRequiredKind(spec, facts) >= 1;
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
                return std::min(PerMille(facts.speciesHoused, spec.target), PerMille(SpeciesInRequiredKind(spec, facts), 1));
            case ZooObjectiveKind::avgWelfareBy:
            {
                if (facts.animals == 0)
                    return 0;
                // mean / welfare = welfareSum / (welfare * animals)
                const auto welfare = PerMille(facts.welfareSum, uint64_t{ spec.welfare } * facts.animals);
                return std::min(PerMille(facts.housedAnimals, spec.target), welfare);
            }
            case ZooObjectiveKind::birthsBy:
                return std::min(
                    { PerMille(facts.births, spec.target), PerMille(facts.housedAnimals, spec.welfare),
                      PerMille(SpeciesInRequiredKind(spec, facts), 1) });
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
                ft.Add<StringId>(SpeciesObjectiveText(spec->requiredKind));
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
                ft.Add<StringId>(
                    spec->requiredKind == ExhibitKind::tank ? STR_ZOO_OBJECTIVE_BIRTHS_AQUARIUM_BY : STR_ZOO_OBJECTIVE_BIRTHS_BY);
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
