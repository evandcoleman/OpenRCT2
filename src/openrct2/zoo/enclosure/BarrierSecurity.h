/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "EnclosureRegistry.h"

#include <cstdint>
#include <span>
#include <vector>

namespace OpenRCT2::Zoo
{
    /**
     * Enclosures are found with the weakest barrier (identity stays per D-104). An animal whose
     * species needs a stronger barrier is housed only if its enclosure is also closed at that
     * strength; otherwise its assignment becomes null and it escapes through the weak walls (D-1406).
     * strengths[i] is the requirement of the animal assigned assignment[i].
     */
    [[nodiscard]] std::vector<EnclosureId> UnhouseWhereBarriersAreTooWeak(
        const IEnclosureMapView& view, const EnclosureRegistry& enclosures, std::span<const EnclosureId> assignment,
        std::span<const uint8_t> strengths, const DetectorOptions& options = {});

    /**
     * A bird is kept only by an aviary (M21, D-3109): its whole boundary is net. An enclosure of any other kind (a net
     * panel swapped for a fence, a glass pane in the ring) no longer holds a flier, so its assignment becomes null and it
     * escapes. A net panel taken away opens the region altogether, which the detector already reports as not enclosed.
     * isFlier[i] is non-zero when the animal assigned assignment[i] flies.
     */
    [[nodiscard]] std::vector<EnclosureId> UnhouseFliersOutsideAviaries(
        const EnclosureRegistry& enclosures, std::span<const EnclosureId> assignment, std::span<const uint8_t> isFlier);
} // namespace OpenRCT2::Zoo
