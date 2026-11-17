/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "HabitatScore.h"

#include "../object/AnimalObject.h"
#include "Habitat.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr uint32_t kFull = 255;
        constexpr uint32_t kPercent = 100;

        uint8_t Share(uint64_t have, uint64_t want)
        {
            if (want == 0)
                return 0;
            return static_cast<uint8_t>(std::min<uint64_t>(have * kFull / want, kFull));
        }

        uint8_t SurfaceScore(const EnclosureHabitat& habitat, const HabitatPreferences& prefs, ObjectEntryIndex preferred)
        {
            if (prefs.preferredSurface.empty())
                return kFull;
            if (preferred == kObjectEntryIndexNull)
                return 0;
            const auto it = std::find_if(habitat.surfaces.begin(), habitat.surfaces.end(), [preferred](const SurfaceTileCount& c) {
                return c.surface == preferred;
            });
            return it == habitat.surfaces.end() ? 0 : Share(it->tiles, habitat.tiles);
        }

        uint8_t FoliageScore(const EnclosureHabitat& habitat, const HabitatPreferences& prefs)
        {
            if (prefs.foliagePercent == 0)
                return kFull;
            // have / tiles against wanted% : foliageTiles x 100 / (tiles x wanted%).
            return Share(uint64_t{ habitat.foliageTiles } * kPercent, uint64_t{ habitat.tiles } * prefs.foliagePercent);
        }

        uint8_t WaterScore(const EnclosureHabitat& habitat, const HabitatPreferences& prefs)
        {
            if (!prefs.needsWater)
                return kFull;
            if (habitat.waterTiles > 0)
                return kFull;
            if (habitat.troughs > 0)
                return prefs.needsFloodedWater ? kTroughOnlyWaterScore : kFull;
            return 0;
        }
    } // namespace

    HabitatScore ScoreHabitat(const EnclosureHabitat& habitat, const HabitatPreferences& prefs, ObjectEntryIndex preferredSurfaceIndex)
    {
        HabitatScore score;
        score.surface = SurfaceScore(habitat, prefs, preferredSurfaceIndex);
        score.foliage = FoliageScore(habitat, prefs);
        score.water = WaterScore(habitat, prefs);
        const auto weighted = uint32_t{ score.surface } * kHabitatSurfaceWeight + uint32_t{ score.foliage } * kHabitatFoliageWeight
            + uint32_t{ score.water } * kHabitatWaterWeight;
        score.overall = static_cast<uint8_t>(weighted / kPercent);
        return score;
    }
} // namespace OpenRCT2::Zoo
