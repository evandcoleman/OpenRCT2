/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "TrackClearance.h"

#include "../../ride/Ride.h"
#include "../../ride/RideData.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    int32_t PenClearanceZ(int32_t surfaceZ, int32_t tallestBarrierTopZ, int32_t tallestStandingHeight)
    {
        const auto barrierHeight = std::max(0, tallestBarrierTopZ - surfaceZ);
        return surfaceZ + std::max(barrierHeight, tallestStandingHeight) + kRideHeadroom;
    }

    namespace
    {
        // Measured in the RCT2-mode capture (m19 tour): the lowest pixel of the car against the vehicle origin, whose
        // height above the element base the headless fixture reads (suspended monorail base + 32, chairlift + 28).
        // 1 z = 1 px at zoom 0. Object JSON carries no sprite extents to read this from.
        constexpr int32_t kSuspendedMonorailDrop = 10;
        constexpr int32_t kChairliftDrop = 3;
        // A suspended ride the zoo doesn't offer, unmeasured: the deepest measured car.
        constexpr int32_t kUnmeasuredHangingDrop = kSuspendedMonorailDrop;
    } // namespace

    int32_t HangingDropZ(ride_type_t rideType)
    {
        if (!GetRideTypeDescriptor(rideType).flags.has(RtdFlag::isSuspended))
            return 0;
        switch (rideType)
        {
            case RIDE_TYPE_SUSPENDED_MONORAIL:
                return kSuspendedMonorailDrop;
            case RIDE_TYPE_CHAIRLIFT:
                return kChairliftDrop;
            default:
                return kUnmeasuredHangingDrop;
        }
    }
} // namespace OpenRCT2::Zoo
