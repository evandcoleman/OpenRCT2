/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "IEnclosureMapView.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace OpenRCT2::Zoo
{
    /**
     * What sort of exhibit an enclosure is (M21, D-3102). Derived from its boundary walls, never saved.
     * - pen: the ordinary fenced pen, and any mix the other two do not claim.
     * - water: at least one glass viewing pane and no net (fences may close the back).
     * - aviary: every boundary edge is net.
     * - tank: a tank in an aquarium building (M24, D-3405). Never detected on the map: a species that lives only in
     *   tanks is refused in every pen, water exhibit and aviary.
     */
    enum class ExhibitKind : uint8_t
    {
        pen,
        water,
        aviary,
        tank,
        count,
    };

    // Stable lower-case name, as the species JSON writes it (`habitat.exhibitKinds`) and the stats report it.
    [[nodiscard]] std::string_view ExhibitKindName(ExhibitKind kind);
    [[nodiscard]] std::optional<ExhibitKind> ExhibitKindFromName(std::string_view name);

    /**
     * The kind of a region from the class of each boundary edge (one entry per edge of the region's perimeter, the
     * edge's wall class already reduced with EdgeClass). An empty perimeter is a pen. Pure.
     */
    [[nodiscard]] ExhibitKind ClassifyKind(std::span<const BarrierClass> perimeter);

    // One edge, several walls on it: net beats glass beats fence, so a low fence under a net panel does not make the
    // edge a fence. An empty list is a fence (the caller only asks about edges that block).
    [[nodiscard]] BarrierClass EdgeClass(std::span<const BarrierClass> walls);
} // namespace OpenRCT2::Zoo
