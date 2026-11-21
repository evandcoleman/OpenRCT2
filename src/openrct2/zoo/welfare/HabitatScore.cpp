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
        constexpr uint32_t kFull = kFullScore;
        constexpr uint32_t kPercent = 100;
        constexpr uint32_t kLandShareTolerance = 30; // percentage points off the band that score 0
        constexpr uint32_t kPoolDepthWeight = 60;    // percent of a pool species' water score that is depth

        uint8_t Share(uint64_t have, uint64_t want)
        {
            if (want == 0)
                return 0;
            return static_cast<uint8_t>(std::min<uint64_t>(have * kFull / want, kFull));
        }
    } // namespace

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

    uint8_t CoverScore(uint32_t coveredTiles, uint32_t tiles, uint8_t wantedPercent)
    {
        // have / tiles against wanted% : covered x 100 / (tiles x wanted%).
        return Share(uint64_t{ coveredTiles } * kPercent, uint64_t{ tiles } * wantedPercent);
    }

    uint8_t WantedShadeShare(const HabitatPreferences& prefs)
    {
        return std::max(prefs.shadeShare, prefs.foliagePercent);
    }

    uint8_t FoliageScore(const EnclosureHabitat& habitat, const HabitatPreferences& prefs)
    {
        // A species that wants shade (M21) counts every shaded tile, foliage or a shade rock, against the larger of
        // its two wants.
        if (prefs.shadeShare > 0)
            return CoverScore(habitat.shadeTiles, habitat.tiles, WantedShadeShare(prefs));
        if (prefs.foliagePercent == 0)
            return kFull;
        return CoverScore(habitat.foliageTiles, habitat.tiles, prefs.foliagePercent);
    }

    uint8_t DryLandPercent(const EnclosureHabitat& habitat)
    {
        const uint32_t tiles = std::max<uint32_t>(habitat.tiles, 1);
        return static_cast<uint8_t>((tiles - std::min<uint32_t>(habitat.waterTiles, tiles)) * kPercent / tiles);
    }

    uint8_t PoolDepthScore(const EnclosureHabitat& habitat, const WaterNeeds& needs)
    {
        return needs.minDeepTiles == 0 ? kFullScore : Share(habitat.deepWaterTiles, needs.minDeepTiles);
    }

    // The share of dry land is a plateau that falls away over kLandShareTolerance points either side of the band.
    uint8_t PoolLandScore(const EnclosureHabitat& habitat, const WaterNeeds& needs)
    {
        const uint32_t dry = DryLandPercent(habitat);
        const uint32_t outside = dry < needs.landShareMin ? needs.landShareMin - dry
            : dry > needs.landShareMax                    ? dry - needs.landShareMax
                                                          : 0;
        return outside >= kLandShareTolerance ? 0 : static_cast<uint8_t>(kFull - outside * kFull / kLandShareTolerance);
    }

    uint8_t WaterScore(const EnclosureHabitat& habitat, const HabitatPreferences& prefs)
    {
        // A pool species (M21): enough deep tiles, and a share of dry land inside its band.
        if (prefs.water.has_value())
        {
            const uint32_t depth = PoolDepthScore(habitat, *prefs.water);
            const uint32_t land = PoolLandScore(habitat, *prefs.water);
            return static_cast<uint8_t>((depth * kPoolDepthWeight + land * (kPercent - kPoolDepthWeight)) / kPercent);
        }
        if (!prefs.needsWater)
            return kFull;
        if (habitat.waterTiles > 0)
            return kFull;
        if (habitat.troughs > 0)
            return prefs.needsFloodedWater ? kTroughOnlyWaterScore : kFull;
        return 0;
    }

    HabitatScore ScoreHabitat(const EnclosureHabitat& habitat, const HabitatPreferences& prefs, ObjectEntryIndex preferredSurfaceIndex)
    {
        // The wrong sort of exhibit suits it not at all (M21, D-3105): an otter left in a pen it was housed in before its
        // glass came down, or a bird whose net was swapped for fence.
        if (!prefs.acceptsKind(habitat.kind))
            return {};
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
