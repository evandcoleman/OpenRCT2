/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "HouseTheme.h"

#include <array>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr std::array kAquarium{ DisplayKind::reef, DisplayKind::jellyfish, DisplayKind::sharkTunnel,
                                        DisplayKind::octopusDen };
        constexpr std::array kReptile{ DisplayKind::terrarium, DisplayKind::habitatCase };
        constexpr std::array kBird{ DisplayKind::aviaryRoom, DisplayKind::habitatCase };
        constexpr std::array kNocturnal{ DisplayKind::nocturnalCase, DisplayKind::terrarium };
        constexpr std::array kSmallMammal{ DisplayKind::habitatCase, DisplayKind::nocturnalCase };
        constexpr std::array kJungle{ DisplayKind::habitatCase, DisplayKind::terrarium, DisplayKind::aviaryRoom };

        constexpr std::array<std::string_view, kHouseThemeCount> kThemeNames = { "aquarium",    "reptile", "bird",
                                                                                 "nocturnal",   "small_mammal", "jungle" };

        template<typename Kinds>
        constexpr DisplayKindSet SetOf(const Kinds& kinds)
        {
            DisplayKindSet set = 0;
            for (const auto kind : kinds)
                set = static_cast<DisplayKindSet>(set | DisplayKindBit(kind));
            return set;
        }
    } // namespace

    std::span<const DisplayKind> DisplayKindsOf(HouseTheme theme)
    {
        switch (theme)
        {
            case HouseTheme::reptile:
                return kReptile;
            case HouseTheme::bird:
                return kBird;
            case HouseTheme::nocturnal:
                return kNocturnal;
            case HouseTheme::smallMammal:
                return kSmallMammal;
            case HouseTheme::jungle:
                return kJungle;
            case HouseTheme::aquarium:
            case HouseTheme::count:
                break;
        }
        return kAquarium;
    }

    DisplayKindSet AllowedDisplayKinds(HouseTheme theme)
    {
        return SetOf(DisplayKindsOf(theme));
    }

    bool ThemeAllows(HouseTheme theme, DisplayKind kind)
    {
        return kind < DisplayKind::count && (AllowedDisplayKinds(theme) & DisplayKindBit(kind)) != 0;
    }

    std::string_view HouseThemeName(HouseTheme theme)
    {
        const auto i = static_cast<size_t>(theme);
        return i < kThemeNames.size() ? kThemeNames[i] : std::string_view{};
    }

    std::optional<HouseTheme> HouseThemeFromName(std::string_view name)
    {
        for (size_t i = 0; i < kThemeNames.size(); i++)
        {
            if (kThemeNames[i] == name)
                return static_cast<HouseTheme>(i);
        }
        return std::nullopt;
    }
} // namespace OpenRCT2::Zoo
