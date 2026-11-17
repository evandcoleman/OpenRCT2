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

namespace OpenRCT2::Zoo
{
    AnimalLifeSummary SummariseAnimalLife(const Animal& animal, const AnimalObject* species, bool parkHasMoney)
    {
        AnimalLifeSummary summary;
        summary.stage = animal.lifeStage(species);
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
