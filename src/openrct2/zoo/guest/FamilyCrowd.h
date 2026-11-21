/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../entity/Guest.h"

#include <cstdint>

namespace OpenRCT2::Zoo
{
    // D-3531: the lowest intensity a zoo guest asks of a ride. Upstream draws 0..4 and half the guests get 4, which no
    // ride in a zoo reaches, so they refused the carousel for being too tame.
    constexpr uint8_t kFamilyMinimumIntensity = 0;

    // The intensity range of a guest generated in a zoo park: the drawn range with its minimum brought down to the
    // family minimum. The maximum keeps the draw, so the timid and the bold are both still in the crowd.
    [[nodiscard]] IntensityRange FamilyIntensity(IntensityRange drawn);
} // namespace OpenRCT2::Zoo
