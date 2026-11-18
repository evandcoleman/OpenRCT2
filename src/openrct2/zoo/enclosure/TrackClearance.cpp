/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "TrackClearance.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    int32_t PenClearanceZ(int32_t surfaceZ, int32_t tallestBarrierTopZ, int32_t tallestStandingHeight)
    {
        const auto barrierHeight = std::max(0, tallestBarrierTopZ - surfaceZ);
        return surfaceZ + std::max(barrierHeight, tallestStandingHeight) + kRideHeadroom;
    }
} // namespace OpenRCT2::Zoo
