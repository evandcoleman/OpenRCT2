/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Care.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        uint16_t IncrementDays(uint16_t days)
        {
            return days == UINT16_MAX ? days : static_cast<uint16_t>(days + 1);
        }

        uint32_t CapChance(uint64_t chance)
        {
            return static_cast<uint32_t>(std::min<uint64_t>(chance, kCareChanceScale));
        }
    } // namespace

    std::string_view AnimalConditionName(AnimalCondition condition)
    {
        switch (condition)
        {
            case AnimalCondition::none:
                return "none";
            case AnimalCondition::ill:
                return "ill";
            case AnimalCondition::injured:
                return "injured";
            case AnimalCondition::count:
                break;
        }
        return "unknown";
    }

    uint32_t IllnessChance(const CareParams& params, const CareInputs& inputs)
    {
        uint64_t chance = params.illnessChance;
        if (inputs.welfare < kIllnessNeglectThreshold || inputs.health < kIllnessNeglectThreshold)
            chance *= kIllnessNeglectFactor;
        if (inputs.dungPenalty >= kIllnessDungPenalty)
            chance *= kIllnessDungFactor;
        chance *= std::max<uint8_t>(inputs.illnessBoost, 1);
        return CapChance(chance);
    }

    uint32_t InjuryChance(const CareParams& params, const CareInputs& inputs)
    {
        uint64_t chance = params.injuryChance;
        if (inputs.escaped || inputs.social <= kInjuryStressedSocial)
            chance *= kInjuryRiskFactor;
        return CapChance(chance);
    }

    AnimalCondition RollCondition(const CareParams& params, const CareInputs& inputs, uint32_t draw)
    {
        const auto illness = IllnessChance(params, inputs);
        if (draw < illness)
            return AnimalCondition::ill;
        if (draw < illness + InjuryChance(params, inputs))
            return AnimalCondition::injured;
        return AnimalCondition::none;
    }

    uint8_t ConditionHealth(const CareParams& params, AnimalCondition condition, uint8_t health, uint8_t nextHealth)
    {
        switch (condition)
        {
            case AnimalCondition::ill:
            {
                const auto base = std::min(health, nextHealth);
                return static_cast<uint8_t>(std::max<int32_t>(base - params.illnessHealthLoss, 0));
            }
            case AnimalCondition::injured:
            {
                const auto ceiling = health > params.injuryHealthCap
                    ? std::max<int32_t>(params.injuryHealthCap, health - kInjuryHealthDrift)
                    : int32_t{ params.injuryHealthCap };
                return static_cast<uint8_t>(std::min<int32_t>(nextHealth, ceiling));
            }
            case AnimalCondition::none:
            case AnimalCondition::count:
                break;
        }
        return nextHealth;
    }

    bool DiesOfCondition(AnimalCondition condition, uint8_t health)
    {
        return condition == AnimalCondition::ill && health == 0;
    }

    bool EscapeDeadlineReached(uint16_t escapedDays)
    {
        return escapedDays >= kEscapeDeadlineDays;
    }

    CareDay AdvanceCareDay(const CareParams* params, const CareRecord& record, const CareRng& rng)
    {
        CareDay day{ record };
        auto& next = day.record;
        next.escapedDays = record.escaped ? IncrementDays(record.escapedDays) : uint16_t{ 0 };
        day.removeEscapee = record.escaped && !record.inCare && EscapeDeadlineReached(next.escapedDays);
        if (params == nullptr || !record.hasCare)
            return day;

        const auto draw = rng(kCareChanceScale);
        if (record.condition != AnimalCondition::none)
        {
            next.conditionDays = IncrementDays(record.conditionDays);
            return day;
        }
        next.condition = RollCondition(*params, record.inputs, draw);
        next.conditionDays = 0;
        day.fellIll = next.condition == AnimalCondition::ill;
        day.gotInjured = next.condition == AnimalCondition::injured;
        return day;
    }

    CareRecord Treat(const CareRecord& record)
    {
        auto treated = record;
        treated.condition = AnimalCondition::none;
        treated.conditionDays = 0;
        return treated;
    }
} // namespace OpenRCT2::Zoo
