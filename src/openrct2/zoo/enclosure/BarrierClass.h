/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdint>

namespace OpenRCT2::Zoo
{
    // What a wall is made of, as far as exhibits care (M21, D-3101): a fence, a glass viewing pane or a net panel. The
    // wall object says (`properties.zooBarrier`); walls without it are fences, as every upstream wall is.
    enum class BarrierClass : uint8_t
    {
        fence,
        glass,
        net,
        // M26 (D-3741): not a wall. A moat stands on a perimeter edge in place of a fence. Never read from a wall object.
        moat,
    };
} // namespace OpenRCT2::Zoo
