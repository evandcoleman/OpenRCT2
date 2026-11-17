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

    // Weights of the habitat score's parts, in percent (they sum to 100).
    constexpr uint8_t kHabitatSurfaceWeight = 40;
    constexpr uint8_t kHabitatFoliageWeight = 30;
    constexpr uint8_t kHabitatWaterWeight = 30;
    // A species that wants a flooded tile makes do with a trough at half marks.
    constexpr uint8_t kTroughOnlyWaterScore = 128;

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
