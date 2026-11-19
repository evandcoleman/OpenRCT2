/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "WelfareTargets.h"

#include "../../Context.h"
#include "../../object/ObjectManager.h"
#include "Compatibility.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        const EnclosureHabitat* FindHabitat(std::span<const EnclosureHabitat> habitats, EnclosureId id)
        {
            const auto it = std::lower_bound(
                habitats.begin(), habitats.end(), id, [](const EnclosureHabitat& h, EnclosureId key) { return h.id < key; });
            return it != habitats.end() && it->id == id ? &*it : nullptr;
        }
    } // namespace

    ObjectEntryIndex LoadedSurfaceIndex(std::string_view identifier)
    {
        return GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(identifier);
    }

    std::vector<SpeciesWelfareTargets> ComputeWelfareTargets(
        std::span<const EnclosureHabitat> habitats, std::span<const SpeciesHeadcount> census, const SpeciesLookup& species,
        const SurfaceIndexLookup& surfaces)
    {
        std::vector<SpeciesWelfareTargets> targets;
        for (const auto& resident : census)
        {
            const auto* object = species(resident.species);
            const auto* habitat = FindHabitat(habitats, resident.enclosure);
            if (object == nullptr || habitat == nullptr)
                continue;
            const auto& prefs = object->getSpecies().habitat;
            const auto surface = prefs.preferredSurface.empty() ? kObjectEntryIndexNull : surfaces(prefs.preferredSurface);
            // The census is sorted by enclosure, so the enclosure's residents are one run of it.
            const auto [first, last] = std::equal_range(
                census.begin(), census.end(), resident, [](const SpeciesHeadcount& x, const SpeciesHeadcount& y) {
                    return x.enclosure < y.enclosure;
                });
            const auto compatible = [&species](ObjectEntryIndex a, ObjectEntryIndex b) {
                const auto* left = species(a);
                const auto* right = species(b);
                return left == nullptr || right == nullptr
                    || AreCompatible(left->getSpecies().habitat, right->getSpecies().habitat);
            };
            const auto friendly = SocialTarget(resident.species, std::span(first, last), compatible);
            const auto social = std::min(friendly, GroupScore(resident.animals, prefs.groupMin, prefs.groupMax));
            targets.push_back({ resident.enclosure, resident.species, ScoreHabitat(*habitat, prefs, surface), social });
        }
        return targets;
    }
} // namespace OpenRCT2::Zoo
