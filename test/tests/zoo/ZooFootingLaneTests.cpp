/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-2827: the lane across a footing tile, as a pure function of the position.

#include <cstdlib>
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
