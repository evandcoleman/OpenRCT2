/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../object/ObjectTypes.h"

#include <cstdint>

namespace OpenRCT2::Zoo
{
    struct EnclosureHabitat;
    struct HabitatPreferences;
    struct WaterNeeds;

    // Weights of the habitat score's parts, in percent (they sum to 100).
    constexpr uint8_t kHabitatSurfaceWeight = 40;
    constexpr uint8_t kHabitatFoliageWeight = 30;
    constexpr uint8_t kHabitatWaterWeight = 30;
    // A species that wants a flooded tile makes do with a trough at half marks.
    constexpr uint8_t kTroughOnlyWaterScore = 128;
    // A part of the score is full at 255. The surface part is a continuous share of tiles with no wanted share to meet,
    // so the habitat tab (D-3490) marks terrain met from three quarters of the tiles up.
    constexpr uint8_t kFullScore = 255;
    constexpr uint8_t kSurfaceMetScore = 191;

    // How well an enclosure suits a species, each part 0-255 (255 = exactly what it wants).
    struct HabitatScore
    {
        uint8_t surface{};
        uint8_t foliage{};
        uint8_t water{};
        uint8_t overall{};

        bool operator==(const HabitatScore&) const = default;
    };

    /**
     * The parts of the score, shared with the habitat tab (D-3490) so that it can never disagree with the welfare.
     * `ScoreHabitat` is built from them.
     */
    // Share of tiles with the preferred terrain (full when the species has no preferred surface).
    [[nodiscard]] uint8_t SurfaceScore(
        const EnclosureHabitat& habitat, const HabitatPreferences& prefs, ObjectEntryIndex preferredSurfaceIndex);
    // `coveredTiles` against `wantedPercent` of `tiles`: full when the share is met, more is not worse.
    [[nodiscard]] uint8_t CoverScore(uint32_t coveredTiles, uint32_t tiles, uint8_t wantedPercent);
    // Foliage, or for a shade species every shaded tile against the larger of its two wants.
    [[nodiscard]] uint8_t FoliageScore(const EnclosureHabitat& habitat, const HabitatPreferences& prefs);
    // The share of shade the scoring holds a shade species to: the larger of its shade and foliage wants.
    [[nodiscard]] uint8_t WantedShadeShare(const HabitatPreferences& prefs);
    [[nodiscard]] uint8_t WaterScore(const EnclosureHabitat& habitat, const HabitatPreferences& prefs);
    // A pool species' two water parts: its deep tiles, and its share of dry land (percent) inside its band.
    [[nodiscard]] uint8_t PoolDepthScore(const EnclosureHabitat& habitat, const WaterNeeds& needs);
    [[nodiscard]] uint8_t PoolLandScore(const EnclosureHabitat& habitat, const WaterNeeds& needs);
    [[nodiscard]] uint8_t DryLandPercent(const EnclosureHabitat& habitat);

    /**
     * Scores `habitat` against a species' preferences (M5, D-14xx). `preferredSurfaceIndex` is the
     * loaded entry of `prefs.preferredSurface` (kObjectEntryIndexNull when it is not loaded, which
     * no tile can then have); it is ignored when the species has no preferred surface.
     * - surface: share of tiles with the preferred terrain.
     * - foliage: share of tiles with foliage against the share wanted (more is not worse).
     * - water: any water source, or for `needsFloodedWater` a flooded tile (a trough scores half).
     * Pure integer maths.
     */
    [[nodiscard]] HabitatScore ScoreHabitat(
        const EnclosureHabitat& habitat, const HabitatPreferences& prefs, ObjectEntryIndex preferredSurfaceIndex);
} // namespace OpenRCT2::Zoo
