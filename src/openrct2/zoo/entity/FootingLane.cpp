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
#include <array>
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
        // A candidate path: its clearance (squared distance from the anchor, capped) and the point its waypoint is.
        struct Scored
        {
            int32_t clearance2{ -1 };
            CoordsXY waypoint;
        };

        // One tile's lane, in coordinates local to the tile (0 to 31 on each axis).
        struct Lane
        {
            CoordsXY anchor;
            CoordsXY forward;
            CoordsXY exit;
            int32_t clearance{};
            int32_t cap2{};
        };

        constexpr int32_t kWaypointMargin = 2;
        constexpr int32_t kTileMax = kCoordsXYStep - 1;

        int32_t Sign(int32_t value)
        {
            return (value > 0) - (value < 0);
        }

        int32_t Distance2(const CoordsXY& a, const CoordsXY& b)
        {
            const auto d = a - b;
            return d.x * d.x + d.y * d.y;
        }

        bool InTile(const CoordsXY& local)
        {
            return local.x >= 0 && local.x <= kTileMax && local.y >= 0 && local.y <= kTileMax;
        }

        // One world unit toward `direction`.
        CoordsXY UnitOf(Direction direction)
        {
            const auto delta = CoordsDirectionDelta[direction & 3];
            return { delta.x / kCoordsXYStep, delta.y / kCoordsXYStep };
        }

        // How far the tile reaches beyond the anchor toward `side`.
        int32_t Room(const CoordsXY& anchor, const CoordsXY& side)
        {
            if (side.x != 0)
                return side.x > 0 ? kTileMax - anchor.x : anchor.x;
            return side.y > 0 ? kTileMax - anchor.y : anchor.y;
        }

        // The two sides of the travel axis, the one with more room first; the right-hand side on a tie.
        std::array<CoordsXY, 2> Sides(const CoordsXY& anchor, const CoordsXY& forward)
        {
            const CoordsXY right{ -forward.y, forward.x };
            const CoordsXY left{ forward.y, -forward.x };
            if (Room(anchor, right) >= Room(anchor, left))
                return { right, left };
            return { left, right };
        }

        // The middle of the exit edge, or the nearest point along it a unit beyond the clearance (more room first).
        CoordsXY ExitPoint(const CoordsXY& anchor, const CoordsXY& forward, int32_t clearance)
        {
            auto middle = CoordsXY{ kCoordsXYHalfTile, kCoordsXYHalfTile } + forward * kCoordsXYHalfTile;
            if (!InTile(middle))
                middle -= forward;
            const auto wanted2 = (clearance + 1) * (clearance + 1);
            const auto sides = Sides(anchor, forward);
            for (int32_t along = 0; along < kCoordsXYStep; along++)
                for (const auto& side : sides)
                    if (const auto point = middle + side * along; InTile(point) && Distance2(point, anchor) >= wanted2)
                        return point;
            return middle;
        }

        // First leg, toward the waypoint: a 45-degree run, then along the axis left over.
        CoordsXY StepOut(const CoordsXY& from, const CoordsXY& to)
        {
            const auto dx = to.x - from.x;
            const auto dy = to.y - from.y;
            if (dx != 0 && (dy == 0 || (std::abs(dx) + std::abs(dy)) % 2 == 0))
                return { from.x + Sign(dx), from.y };
            return { from.x, from.y + Sign(dy) };
        }

        // Second leg, toward the exit point: along the longer axis, then a 45-degree run.
        CoordsXY StepIn(const CoordsXY& from, const CoordsXY& to)
        {
            const auto dx = to.x - from.x;
            const auto dy = to.y - from.y;
            if (dx != 0 && std::abs(dx) >= std::abs(dy))
                return { from.x + Sign(dx), from.y };
            return { from.x, from.y + Sign(dy) };
        }

        // The clearance of the path from `here` (not counting it) through `waypoint` to the exit point, capped at the
        // lane's; -1 once it is no better than `bound`.
        int32_t PathClearance2(const Lane& lane, CoordsXY here, const CoordsXY& waypoint, int32_t bound)
        {
            auto worst = lane.cap2;
            const auto visit = [&](const CoordsXY& point) {
                worst = std::min(worst, Distance2(point, lane.anchor));
                return worst > bound;
            };
            while (here != waypoint)
                if (here = StepOut(here, waypoint); !visit(here))
                    return -1;
            while (here != lane.exit)
                if (here = StepIn(here, lane.exit); !visit(here))
                    return -1;
            return worst;
        }

        CoordsXY ClampInside(const CoordsXY& local)
        {
            return { std::clamp(local.x, kWaypointMargin, kTileMax - kWaypointMargin),
                     std::clamp(local.y, kWaypointMargin, kTileMax - kWaypointMargin) };
        }

        // Straight on, then beside, before and after the anchor, on the side with more room and then the other.
        std::array<CoordsXY, 7> PreferredWaypoints(const Lane& lane, const CoordsXY& here)
        {
            const auto beside = lane.clearance + 1;
            // The smallest diagonal offset (k, k) at least `beside` from the anchor.
            auto diagonal = 1;
            while (2 * diagonal * diagonal < beside * beside)
                diagonal++;
            std::array<CoordsXY, 7> waypoints{ here };
            size_t next = 1;
            for (const auto& side : Sides(lane.anchor, lane.forward))
            {
                waypoints[next++] = ClampInside(lane.anchor + side * beside);
                waypoints[next++] = ClampInside(lane.anchor + side * diagonal - lane.forward * diagonal);
                waypoints[next++] = ClampInside(lane.anchor + side * diagonal + lane.forward * diagonal);
            }
            return waypoints;
        }

        void Consider(const Lane& lane, const CoordsXY& here, const CoordsXY& waypoint, Scored& best)
        {
            const auto clearance2 = PathClearance2(lane, here, waypoint, best.clearance2);
            if (clearance2 > best.clearance2)
                best = { clearance2, waypoint };
        }

        // The waypoint the walk heads for from `here`: the first preferred one whose path keeps the clearance, else the
        // first, nearest the lane beside the anchor first, whose path keeps furthest from it (D-2827).
        CoordsXY ChooseWaypoint(const Lane& lane, const CoordsXY& here)
        {
            const auto preferred = PreferredWaypoints(lane, here);
            Scored best;
            for (const auto& waypoint : preferred)
            {
                Consider(lane, here, waypoint, best);
                if (best.clearance2 >= lane.cap2)
                    return best.waypoint;
            }
            const auto& origin = preferred[1];
            for (int32_t ring = 1; ring <= 2 * kTileMax; ring++)
                for (int32_t y = 0; y <= kTileMax; y++)
                    for (int32_t x = 0; x <= kTileMax; x++)
                    {
                        if (std::abs(x - origin.x) + std::abs(y - origin.y) != ring)
                            continue;
                        Consider(lane, here, { x, y }, best);
                        if (best.clearance2 >= lane.cap2)
                            return best.waypoint;
                    }
            return best.waypoint;
        }

        // One unit along the lane from `here`, a point of the tile.
        CoordsXY LaneUnit(const Lane& lane, const CoordsXY& here)
        {
            if (here == lane.exit)
                return here + lane.forward;
            const auto waypoint = ChooseWaypoint(lane, here);
            return here != waypoint ? StepOut(here, waypoint) : StepIn(here, lane.exit);
        }
    } // namespace

    CoordsXY LaneStep(
        const CoordsXY& position, const TileCoordsXY& footing, const CoordsXY& anchor, Direction travel, int32_t clearance,
        int32_t units)
    {
        const auto origin = footing.toCoordsXY();
        Lane lane{ anchor - origin, UnitOf(travel), {}, clearance, 0 };
        lane.exit = ExitPoint(lane.anchor, lane.forward, clearance);
        // No path can keep further from the anchor than the exit point it must reach.
        lane.cap2 = std::min(clearance * clearance, Distance2(lane.exit, lane.anchor));
        auto here = position - origin;
        for (int32_t unit = 0; unit < units && InTile(here); unit++)
            here = LaneUnit(lane, here);
        return here + origin;
    }
} // namespace OpenRCT2::Zoo
