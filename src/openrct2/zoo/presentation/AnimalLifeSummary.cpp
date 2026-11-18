/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalLifeSummary.h"

#include "../entity/Animal.h"
#include "../object/AnimalObject.h"

#include <limits>

namespace OpenRCT2::Zoo
{
    namespace
    {
        CareStatus CareStatusOf(const Animal& animal)
        {
            if (animal.state == AnimalState::beingTreated)
                return CareStatus::beingTreated;
            switch (animal.condition)
            {
                case AnimalCondition::ill:
                    return CareStatus::ill;
                case AnimalCondition::injured:
                    return CareStatus::injured;
                default:
                    return CareStatus::healthy;
            }
        }

        EscapeStatus EscapeStatusOf(const Animal& animal)
        {
            switch (animal.state)
            {
                case AnimalState::unhoused:
                    return EscapeStatus::escaped;
                case AnimalState::sedated:
                    return EscapeStatus::sedated;
                case AnimalState::led:
                    return EscapeStatus::ledHome;
                default:
                    return EscapeStatus::housed;
            }
        }

        // Day counters are 0 on the first day; the window counts from 1.
        uint16_t DayNumber(uint16_t days)
        {
            return days < std::numeric_limits<uint16_t>::max() ? static_cast<uint16_t>(days + 1) : days;
        }
    } // namespace

    AnimalLifeSummary SummariseAnimalLife(const Animal& animal, const AnimalObject* species, bool parkHasMoney)
    {
        AnimalLifeSummary summary;
        summary.stage = animal.lifeStage(species);
        summary.care = CareStatusOf(animal);
        if (animal.condition != AnimalCondition::none)
            summary.conditionDay = DayNumber(animal.conditionDays);
        summary.escape = EscapeStatusOf(animal);
        if (summary.escape == EscapeStatus::escaped)
            summary.escapeDay = DayNumber(animal.escapedDays);
        if (species != nullptr && parkHasMoney)
            summary.saleValue = SaleValue(species->getSpecies().price, summary.stage, animal.welfare);

        const auto& lifecycle = species != nullptr ? species->getSpecies().lifecycle : std::nullopt;
        if (!lifecycle.has_value() || animal.lifespanDays == 0)
            return summary;
        summary.hasLifecycle = true;
        summary.sex = animal.sex;
        summary.ageDays = animal.ageDays;
        if (animal.isPregnant())
        {
            summary.daysToBirth = static_cast<uint16_t>(
                animal.pregnancyDays < lifecycle->gestationDays ? lifecycle->gestationDays - animal.pregnancyDays : 0);
            summary.expectedYoung = animal.litter;
        }
        return summary;
    }
} // namespace OpenRCT2::Zoo
