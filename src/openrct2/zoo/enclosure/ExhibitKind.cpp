/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ExhibitKind.h"

#include <algorithm>
#include <array>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr std::array<std::string_view, static_cast<size_t>(ExhibitKind::count)> kNames = { "pen", "water", "aviary",
                                                                                                         "tank" };
    } // namespace

    std::string_view ExhibitKindName(ExhibitKind kind)
    {
        return static_cast<size_t>(kind) < kNames.size() ? kNames[static_cast<size_t>(kind)] : "pen";
    }

    std::optional<ExhibitKind> ExhibitKindFromName(std::string_view name)
    {
        const auto it = std::find(kNames.begin(), kNames.end(), name);
        if (it == kNames.end())
            return std::nullopt;
        return static_cast<ExhibitKind>(it - kNames.begin());
    }

    BarrierClass EdgeClass(std::span<const BarrierClass> walls)
    {
        if (std::find(walls.begin(), walls.end(), BarrierClass::net) != walls.end())
            return BarrierClass::net;
        if (std::find(walls.begin(), walls.end(), BarrierClass::glass) != walls.end())
            return BarrierClass::glass;
        return BarrierClass::fence;
    }

    ExhibitKind ClassifyKind(std::span<const BarrierClass> perimeter)
    {
        if (perimeter.empty())
            return ExhibitKind::pen;
        const bool allNet = std::all_of(perimeter.begin(), perimeter.end(), [](BarrierClass c) { return c == BarrierClass::net; });
        if (allNet)
            return ExhibitKind::aviary;
        const bool anyNet = std::any_of(perimeter.begin(), perimeter.end(), [](BarrierClass c) { return c == BarrierClass::net; });
        const bool anyGlass = std::any_of(perimeter.begin(), perimeter.end(), [](BarrierClass c) { return c == BarrierClass::glass; });
        return anyGlass && !anyNet ? ExhibitKind::water : ExhibitKind::pen;
    }
} // namespace OpenRCT2::Zoo
