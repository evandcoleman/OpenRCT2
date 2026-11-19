/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FootingLane.h"

#include "../../world/Map.h"

#include <algorithm>
#include <cstdlib>

namespace OpenRCT2::Zoo
{
    int32_t BodyHalfWidth(int32_t standingHeight)
    {
        return std::max(1, standingHeight / 8);
    }

    int32_t FootingClearance(int32_t standingHeight)
    {
        return std::min(kMaxLaneClearance, kPylonHalfExtent + BodyHalfWidth(standingHeight));
    }

    namespace
    {
        int32_t Dot(const CoordsXY& a, const CoordsXY& b)
        {
            return a.x * b.x + a.y * b.y;
        }

        int32_t Sign(int32_t value)
        {
            return (value > 0) - (value < 0);
        }

        // One world unit toward `direction`.
        CoordsXY UnitOf(Direction direction)
        {
            const auto delta = CoordsDirectionDelta[direction & 3];
            return { delta.x / kCoordsXYStep, delta.y / kCoordsXYStep };
        }
    } // namespace

    int32_t LaneOffset(int32_t ahead, int32_t clearance)
    {
        const auto fromEdge = kCoordsXYHalfTile - std::abs(ahead);
        return fromEdge <= 0 ? 0 : std::min(clearance, (fromEdge + 1) / 2);
    }

    CoordsXY LaneStep(
        const CoordsXY& position, const TileCoordsXY& footing, const CoordsXY& anchor, Direction travel, int32_t clearance,
        int32_t units)
    {
        const auto forward = UnitOf(travel);
        const CoordsXY right{ -forward.y, forward.x };
        // Where the walk leaves: the first point of the next tile on the centre line.
        auto exit = footing.toCoordsXY().toTileCentre() + forward * kCoordsXYHalfTile;
        if (TileCoordsXY(exit) == footing)
            exit += forward;
        const auto clear = [&anchor, clearance](const CoordsXY& point) {
            const auto offset = point - anchor;
            return Dot(offset, offset) >= clearance * clearance;
        };

        auto here = position;
        for (int32_t unit = 0; unit < units && TileCoordsXY(here) == footing; unit++)
        {
            // Off to the side of the anchor, or to the right when in line with it.
            const auto beside = Dot(here - anchor, right);
            const auto away = here + right * (beside != 0 ? Sign(beside) : 1);
            // Ramp out to the lane before the next unit forward needs it, one unit aside per two ahead.
            if (std::abs(beside) < LaneOffset(Dot(here + forward - anchor, forward), clearance))
            {
                here = away;
                continue;
            }
            // Back to the centre line by the exit, diagonally, where it and the next unit ahead are clear.
            const auto ahead = Dot(exit - here, forward);
            const auto aside = Dot(exit - here, right);
            const auto inward = here + right * Sign(aside);
            if (aside != 0 && std::abs(aside) >= ahead && clear(inward) && clear(inward + forward))
                here = inward;
            else if (clear(here + forward))
                here += forward;
            else
                here = away;
        }
        return here;
    }
} // namespace OpenRCT2::Zoo
