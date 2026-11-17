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
} // namespace OpenRCT2::Zoo
