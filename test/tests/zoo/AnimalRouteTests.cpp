/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FakeEnclosureMapView.h"

#include <gtest/gtest.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/entity/AnimalRoute.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // U shape: arms x = 4 and x = 6 (y 4..7) joined along y = 7; the notch (5, 4..6) is
    // walled off from both arms.
    FakeEnclosureMapView UShape()
    {
        FakeEnclosureMapView view(12, 12);
        view.fenceRect({ 4, 4 }, { 6, 7 });
        for (int32_t y = 4; y <= 6; y++)
            view.wall({ 4, y }, kEast).wall({ 6, y }, kWest);
        view.wall({ 5, 6 }, kNorth);
        return view;
    }
} // namespace

TEST(ZooAnimalRoute, FollowsShortestRouteAroundACorner)
{
    const auto view = UShape();
    EnclosureRegistry registry;
    const auto id = registry.createForRegion(view, { 4, 7 });
    ASSERT_TRUE(id.has_value());
    const auto& u = *registry.get(*id);
    ASSERT_EQ(u.tiles.size(), 9u);

    // From the top of the right arm, down the arm, along the bottom, up the left arm.
    TileCoordsXY at{ 6, 4 };
    const TileCoordsXY goal{ 4, 4 };
    const std::vector<Direction> expected = { kNorth, kNorth, kNorth, kWest, kWest, kSouth, kSouth, kSouth };
    std::vector<Direction> taken;
    while (at != goal && taken.size() < 20)
    {
        const auto step = NextStepToward(u, view, at, goal);
        ASSERT_TRUE(step.has_value()) << at.x << "," << at.y;
        taken.push_back(*step);
        at = at + TileCoordsXY{ CoordsDirectionDelta[*step] };
    }
    EXPECT_EQ(taken, expected);
    EXPECT_FALSE(NextStepToward(u, view, goal, goal).has_value()); // already there
}

TEST(ZooAnimalRoute, UnreachableGoalHasNoStep)
{
    auto view = UShape();
    EnclosureRegistry registry;
    const auto id = registry.createForRegion(view, { 4, 7 });
    ASSERT_TRUE(id.has_value());
    // A fence added since detection (the registry is stale until the next zoo tick).
    view.wall({ 5, 7 }, kEast);
    EXPECT_FALSE(NextStepToward(*registry.get(*id), view, { 6, 4 }, { 4, 4 }).has_value());
    // Goals outside the enclosure are unreachable too.
    EXPECT_FALSE(NextStepToward(*registry.get(*id), view, { 6, 4 }, { 5, 5 }).has_value());
}
