/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "TankKind.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace OpenRCT2::Zoo
{
    /**
     * Exhibit house themes (M26, D-3731, D-3732). Every theme is a ride object of the aquarium ride type; the object
     * names its theme and the house's displays follow from it. The values are not saved: the theme comes from the
     * ride's object, so append only.
     */
    enum class HouseTheme : uint8_t
    {
        aquarium,
        reptile,
        bird,
        nocturnal,
        smallMammal,
        jungle,
        count,
    };
    constexpr uint8_t kHouseThemeCount = static_cast<uint8_t>(HouseTheme::count);

    // A set of house themes, one bit per HouseTheme (D-3768): the houses a species belongs in.
    using HouseThemeSet = uint8_t;
    [[nodiscard]] constexpr HouseThemeSet HouseThemeBit(HouseTheme theme)
    {
        return static_cast<HouseThemeSet>(1u << static_cast<uint8_t>(theme));
    }

    // The display kinds a house of `theme` may hold, in the order its window lists them and its object carries their
    // icons.
    [[nodiscard]] std::span<const DisplayKind> DisplayKindsOf(HouseTheme theme);
    [[nodiscard]] DisplayKindSet AllowedDisplayKinds(HouseTheme theme);
    [[nodiscard]] bool ThemeAllows(HouseTheme theme, DisplayKind kind);

    // Stable lowercase names ("aquarium", "reptile", "bird", "nocturnal", "small_mammal", "jungle") for objects.
    [[nodiscard]] std::string_view HouseThemeName(HouseTheme theme);
    [[nodiscard]] std::optional<HouseTheme> HouseThemeFromName(std::string_view name);
} // namespace OpenRCT2::Zoo
