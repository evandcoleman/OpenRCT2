/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../localisation/Formatter.h"
#include "../../localisation/StringIdType.h"
#include "HabitatNeeds.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace OpenRCT2::Zoo
{
    // A list of species longer than this names the first few and then "+N more", so a card's wrapped row stays within the
    // rows reserved for it however many species mix.
    constexpr size_t kHabitatMaxListedSpecies = 3;

    /**
     * One line of the habitat tab or the species card: a format string and its arguments, strings first, then
     * numbers, and the verdict that picks the tick or cross.
     */
    struct HabitatLine
    {
        StringId format{};
        NeedMark mark{ NeedMark::target };
        std::vector<std::string> strings;
        std::vector<uint16_t> numbers;

        // The arguments in format order. `strings` must outlive the formatter's use.
        [[nodiscard]] Formatter formatter() const;
    };

    // How a row's names become text (the window passes the loaded objects and the language, tests pass stand-ins).
    struct HabitatTextNames
    {
        std::function<std::string(ObjectEntryIndex)> species;
        std::function<std::string(const std::string& surfaceIdentifier)> surface;
        std::function<std::string(StringId)> text;
    };

    // The line for one row: a pen row when it has a verdict, a species-card row when it is a target.
    [[nodiscard]] HabitatLine DescribeLine(const HabitatNeedRow& row, const HabitatTextNames& names);
} // namespace OpenRCT2::Zoo
