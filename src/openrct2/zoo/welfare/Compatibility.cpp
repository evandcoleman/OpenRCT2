/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Compatibility.h"

#include "../object/AnimalObject.h"

#include <algorithm>
#include <iterator>

namespace OpenRCT2::Zoo
{
    bool AreCompatible(const HabitatPreferences& a, const HabitatPreferences& b)
    {
        const auto& left = a.compatibilityGroups;
        const auto& right = b.compatibilityGroups;
        // A species with no groups mixes with anyone, unless one of the two is exclusive (D-3622): then the pair needs a
        // group in common, or to be the same kind, which an exclusive species is always at ease with.
        if (a.exclusive || b.exclusive)
        {
            if (a == b)
                return true;
        }
        else if (left.empty() || right.empty())
            return true;
        // Both lists are sorted and unique (AnimalObject's loader).
        std::vector<std::string> shared;
        std::set_intersection(left.begin(), left.end(), right.begin(), right.end(), std::back_inserter(shared));
        return !shared.empty();
    }

    CompatibilityLookup MakeCompatibilityLookup(const SpeciesLookup& species)
    {
        return [species](ObjectEntryIndex a, ObjectEntryIndex b) {
            const auto* left = species(a);
            const auto* right = species(b);
            return left == nullptr || right == nullptr || AreCompatible(left->getSpecies().habitat, right->getSpecies().habitat);
        };
    }

    uint8_t GroupScore(uint32_t own, uint8_t groupMin, uint8_t groupMax)
    {
        constexpr uint32_t kFull = 255;
        if (groupMin == 0)
            return static_cast<uint8_t>(kFull);
        if (own < groupMin)
            return static_cast<uint8_t>(own * kFull / groupMin);
        return own > groupMax ? static_cast<uint8_t>(groupMax * kFull / own) : static_cast<uint8_t>(kFull);
    }

    uint8_t SocialTarget(ObjectEntryIndex species, std::span<const SpeciesHeadcount> residents, const CompatibilityLookup& compatible)
    {
        constexpr uint32_t kFull = 255;
        uint32_t others = 0;
        uint32_t friendly = 0;
        for (const auto& resident : residents)
        {
            const uint32_t count = resident.species == species ? resident.animals - std::min<uint32_t>(resident.animals, 1)
                                                               : resident.animals;
            others += count;
            if (resident.species == species || compatible(species, resident.species))
                friendly += count;
        }
        return others == 0 ? kFull : static_cast<uint8_t>(friendly * kFull / others);
    }
} // namespace OpenRCT2::Zoo
