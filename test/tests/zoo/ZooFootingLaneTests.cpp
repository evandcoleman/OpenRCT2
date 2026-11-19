/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-2827: the lane across a footing tile, as a pure function of the position.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <set>
#include <gtest/gtest.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/entity/FootingLane.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/paint/Paint.Animal.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;

namespace
{
    constexpr TileCoordsXY kFooting{ 9, 11 };
    constexpr int32_t kMaxUnits = 200;

    CoordsXY Unit(Direction d)
    {
        return { CoordsDirectionDelta[d].x / kCoordsXYStep, CoordsDirectionDelta[d].y / kCoordsXYStep };
    }

    // The first point inside `tile` on its centre line, entering it toward `travel`.
    CoordsXY EntryPoint(const TileCoordsXY& tile, Direction travel)
    {
        auto point = tile.toCoordsXY().toTileCentre() - Unit(travel) * kCoordsXYHalfTile;
        if (TileCoordsXY(point) != tile)
            point += Unit(travel);
        return point;
    }

    struct Walk
    {
        std::vector<CoordsXY> points;
        std::string problem;
    };

    // Walks the lane one unit at a time from `from` until it leaves the footing tile.
    Walk WalkLane(CoordsXY from, const CoordsXY& anchor, Direction travel, int32_t clearance)
    {
        Walk walk{ { from }, {} };
        for (int32_t i = 0; i < kMaxUnits && TileCoordsXY(walk.points.back()) == kFooting; i++)
        {
            const auto here = walk.points.back();
            const auto next = LaneStep(here, kFooting, anchor, travel, clearance, 1);
            const auto step = std::abs(next.x - here.x) + std::abs(next.y - here.y);
            if (step != 1)
                walk.problem += "step of " + std::to_string(step) + " at " + std::to_string(i) + "; ";
            walk.points.push_back(next);
        }
        if (TileCoordsXY(walk.points.back()) == kFooting)
            walk.problem += "never left the footing tile; ";
        for (const auto& p : walk.points)
        {
            if (TileCoordsXY(p) != kFooting)
                continue;
            const auto dx = p.x - anchor.x;
            const auto dy = p.y - anchor.y;
            if (dx * dx + dy * dy < clearance * clearance)
                walk.problem += "too close at " + std::to_string(p.x) + "," + std::to_string(p.y) + "; ";
        }
        return walk;
    }
} // namespace

TEST(ZooFootingLane, StraightCrossingKeepsClearAndRejoinsTheCentreLine)
{
    const auto anchor = kFooting.toCoordsXY().toTileCentre();
    for (Direction travel = 0; travel < kNumOrthogonalDirections; travel++)
    {
        for (int32_t clearance = 1; clearance <= kMaxLaneClearance; clearance++)
        {
            const auto walk = WalkLane(EntryPoint(kFooting, travel), anchor, travel, clearance);
            EXPECT_EQ(walk.problem, "") << "travel " << int(travel) << ", clearance " << clearance;
            const auto next = kFooting + TileCoordsXY{ Unit(travel).x, Unit(travel).y };
            EXPECT_EQ(walk.points.back(), EntryPoint(next, travel))
                << "leaves on the next tile's centre line, travel " << int(travel) << ", clearance " << clearance;
        }
    }
}

TEST(ZooFootingLane, PassesOnTheRightOfACentredPylonAndAwayFromAnOffsetOne)
{
    constexpr Direction kTravel = 1; // +y
    constexpr int32_t kClearance = 6;
    const auto centre = kFooting.toCoordsXY().toTileCentre();
    const auto lateral = [](const Walk& walk, const CoordsXY& centre) {
        int32_t widest = 0;
        for (const auto& p : walk.points)
            if (std::abs(p.x - centre.x) > std::abs(widest))
                widest = p.x - centre.x;
        return widest;
    };
    // Travel +y; its right-hand side, (-dy, dx), is -x.
    const auto centred = WalkLane(EntryPoint(kFooting, kTravel), centre, kTravel, kClearance);
    EXPECT_EQ(centred.problem, "");
    EXPECT_LT(lateral(centred, centre), 0) << "a centred pylon is passed on the right";
    const auto offset = WalkLane(EntryPoint(kFooting, kTravel), centre + CoordsXY{ -2, 0 }, kTravel, kClearance);
    EXPECT_EQ(offset.problem, "");
    EXPECT_GT(lateral(offset, centre), 0) << "a pylon off to the right is passed on the left";
}

TEST(ZooFootingLane, TurningOnTheFootingKeepsClear)
{
    // In from the tile's -x edge heading +x, out through its +y edge.
    const auto anchor = kFooting.toCoordsXY().toTileCentre();
    for (int32_t clearance = 1; clearance <= kMaxLaneClearance; clearance++)
    {
        const auto walk = WalkLane(EntryPoint(kFooting, 2), anchor, 1, clearance);
        EXPECT_EQ(walk.problem, "") << "clearance " << clearance;
        EXPECT_EQ(walk.points.back(), EntryPoint(kFooting + TileCoordsXY{ 0, 1 }, 1)) << "clearance " << clearance;
    }
}

// D-2827: beside a support the animal's sort box is its body only, so it never takes in the anchor of a support the
// lane keeps it clear of; elsewhere it keeps its footprint box.
TEST(ZooFootingLane, SortBoxBesideASupportNeverTakesInTheAnchor)
{
    for (const int32_t standingHeight : { 8, 16, 32, 48, 64 })
    {
        AnimalSpecies species;
        species.standingHeight = standingHeight;
        const auto clearance = FootingClearance(standingHeight);
        const auto box = AnimalBoundBox(species, 0, true);
        for (int32_t dx = -kCoordsXYHalfTile; dx <= kCoordsXYHalfTile; dx++)
        {
            for (int32_t dy = -kCoordsXYHalfTile; dy <= kCoordsXYHalfTile; dy++)
            {
                if (dx * dx + dy * dy < clearance * clearance)
                    continue;
                // The anchor at (dx, dy) from the animal.
                const bool inside = dx >= box.offset.x && dx <= box.offset.x + box.length.x && dy >= box.offset.y
                    && dy <= box.offset.y + box.length.y;
                EXPECT_FALSE(inside) << "standing " << standingHeight << ", anchor at " << dx << "," << dy;
                if (inside)
                    return;
            }
        }
        const auto open = AnimalBoundBox(species, 0, false);
        EXPECT_EQ(open.length.x, 24) << "away from supports the box is the footprint's, as before";
    }
}

namespace
{
    // The metal support anchors a footing can have, from the tile's origin (MetalSupportAnchor's table).
    constexpr std::array<CoordsXY, 9> kAnchors = { CoordsXY{ 4, 4 }, { 28, 4 }, { 4, 28 }, { 28, 28 }, { 16, 16 },
                                                   { 16, 4 },        { 4, 16 },  { 28, 16 }, { 16, 28 } };
    constexpr int32_t kMaxSteps = 256;

    double SegmentDistance(const CoordsXY& a, const CoordsXY& b, const CoordsXY& p)
    {
        const double abx = b.x - a.x, aby = b.y - a.y, apx = p.x - a.x, apy = p.y - a.y;
        const double length2 = abx * abx + aby * aby;
        const double t = length2 == 0 ? 0 : std::clamp((apx * abx + apy * aby) / length2, 0.0, 1.0);
        const double dx = apx - t * abx, dy = apy - t * aby;
        return std::sqrt(dx * dx + dy * dy);
    }

    // Whether some waypoint inside the tile gives a two-segment route from `from` to the exit that stays a unit
    // beyond the clearance (the slack a unit-step walk of those segments needs): where meeting it is possible.
    bool ClearRoutePossible(const CoordsXY& from, const CoordsXY& exit, const CoordsXY& anchor, int32_t clearance)
    {
        const auto origin = kFooting.toCoordsXY();
        for (int32_t y = 0; y < kCoordsXYStep; y++)
            for (int32_t x = 0; x < kCoordsXYStep; x++)
            {
                const auto waypoint = origin + CoordsXY{ x, y };
                if (SegmentDistance(from, waypoint, anchor) >= clearance + 1
                    && SegmentDistance(waypoint, exit, anchor) >= clearance + 1)
                    return true;
            }
        return false;
    }

    struct LaneRun
    {
        std::string problem;
        bool tooClose{};
    };

    // Walks the lane unit by unit from `start` and reports oscillation, a step that is not one unit, leaving the tile
    // other than into the exit tile, not leaving within kMaxSteps, and coming within the clearance.
    LaneRun RunLane(const CoordsXY& start, const CoordsXY& anchor, Direction travel, int32_t clearance)
    {
        LaneRun run;
        const auto exitTile = kFooting + TileCoordsXY{ Unit(travel).x, Unit(travel).y };
        std::set<std::pair<int32_t, int32_t>> seen;
        auto here = start;
        for (int32_t i = 0; i < kMaxSteps && TileCoordsXY(here) == kFooting; i++)
        {
            if (!seen.insert({ here.x, here.y }).second)
            {
                run.problem = "repeats " + std::to_string(here.x) + "," + std::to_string(here.y);
                return run;
            }
            const auto offset = here - anchor;
            if (offset.x * offset.x + offset.y * offset.y < clearance * clearance && i > 0)
                run.tooClose = true;
            const auto next = LaneStep(here, kFooting, anchor, travel, clearance, 1);
            if (std::abs(next.x - here.x) + std::abs(next.y - here.y) != 1)
            {
                run.problem = "a step that is not one unit at " + std::to_string(here.x) + "," + std::to_string(here.y);
                return run;
            }
            here = next;
        }
        if (TileCoordsXY(here) == kFooting)
            run.problem = "still on the footing after " + std::to_string(kMaxSteps) + " steps";
        else if (TileCoordsXY(here) != exitTile)
            run.problem = "left sideways at " + std::to_string(here.x) + "," + std::to_string(here.y);
        return run;
    }

    CoordsXY ExitPoint(Direction travel)
    {
        return EntryPoint(kFooting + TileCoordsXY{ Unit(travel).x, Unit(travel).y }, travel);
    }

    std::string Case(
        const CoordsXY& anchorLocal, Direction travel, int32_t clearance, std::string_view kind, const CoordsXY& start)
    {
        const auto local = start - kFooting.toCoordsXY();
        return "anchor " + std::to_string(anchorLocal.x) + "," + std::to_string(anchorLocal.y) + " travel "
            + std::to_string(travel) + " clearance " + std::to_string(clearance) + " " + std::string(kind) + " from "
            + std::to_string(local.x) + "," + std::to_string(local.y);
    }
} // namespace

// M18 review of D-2827: every anchor, direction, entry and clearance; and every centre-line start (a save made
// mid-squeeze). The walk never revisits a point, always leaves within kMaxSteps, only through the exit edge, and keeps
// the clearance wherever a waypoint inside the tile allows it.
TEST(ZooFootingLane, EveryAnchorDirectionAndEntryLeavesThroughTheExitWithoutOscillating)
{
    const auto centre = kFooting.toCoordsXY().toTileCentre();
    std::vector<std::string> failures;
    for (const auto& anchorLocal : kAnchors)
    {
        const auto anchor = kFooting.toCoordsXY() + anchorLocal;
        for (Direction travel = 0; travel < kNumOrthogonalDirections; travel++)
        {
            const auto exit = ExitPoint(travel);
            for (int32_t clearance = 3; clearance <= kMaxLaneClearance; clearance++)
            {
                std::vector<std::pair<std::string, CoordsXY>> starts = {
                    { "straight", EntryPoint(kFooting, travel) },
                    { "turn", EntryPoint(kFooting, static_cast<Direction>((travel + 1) & 3)) },
                    { "turn", EntryPoint(kFooting, static_cast<Direction>((travel + 3) & 3)) },
                };
                for (int32_t k = -kCoordsXYHalfTile; k < kCoordsXYHalfTile; k++)
                    for (const auto axis : { Unit(travel), Unit(static_cast<Direction>((travel + 1) & 3)) })
                        if (const auto point = centre + axis * k; TileCoordsXY(point) == kFooting)
                            starts.push_back({ "centre-line", point });
                for (const auto& [kind, start] : starts)
                {
                    const auto run = RunLane(start, anchor, travel, clearance);
                    if (!run.problem.empty())
                        failures.push_back(Case(anchorLocal, travel, clearance, kind, start) + ": " + run.problem);
                    const auto offset = start - anchor;
                    const bool startClear = offset.x * offset.x + offset.y * offset.y >= clearance * clearance;
                    if (run.tooClose && startClear && ClearRoutePossible(start, exit, anchor, clearance))
                        failures.push_back(Case(anchorLocal, travel, clearance, kind, start) + ": too close");
                }
            }
        }
    }
    std::string report;
    for (size_t i = 0; i < failures.size() && i < 12; i++)
        report += failures[i] + "\n";
    EXPECT_TRUE(failures.empty()) << failures.size() << " failures, first:\n" << report;
}

// The review's cases (lane2.py): an anchor at (16, 4) going -y stuck jittering between (21, 0) and (22, 0); an anchor
// at (28, 4) entered from the east going -y left sideways at (32, 14).
TEST(ZooFootingLane, ReviewCasesLeaveThroughTheExit)
{
    const auto origin = kFooting.toCoordsXY();
    const auto stuck = RunLane(origin + CoordsXY{ 21, 0 }, origin + CoordsXY{ 16, 4 }, 3, 6);
    EXPECT_EQ(stuck.problem, "");
    const auto sideways = RunLane(EntryPoint(kFooting, 0), origin + CoordsXY{ 28, 4 }, 3, 6);
    EXPECT_EQ(sideways.problem, "");
}
