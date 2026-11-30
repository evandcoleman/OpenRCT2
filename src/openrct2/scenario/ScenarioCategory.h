/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/EnumUtils.hpp"
#include "../localisation/StringIdType.h"

namespace OpenRCT2::Scenario
{
    enum class Category : uint8_t
    {
        // RCT2 categories (keep order)
        beginner,
        challenging,
        expert,
        real,
        other,

        // OpenRCT2 categories
        dlc,
        buildYourOwn,
        competitions,
        timeMachine,
        katysDreamworld,

        count,
    };

    extern const StringId kScenarioCategoryStringIds[EnumValue(Category::count)];

    // The scenario list heading for a category. Zoo parks (D-3802) filed under "real" read "Real Zoos", not "Real Parks".
    StringId ScenarioCategoryHeading(Category category, bool isZooPark);
} // namespace OpenRCT2::Scenario
