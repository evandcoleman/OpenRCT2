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

namespace
{
    // The first step from (5, 4) to (5, 8) in a 3 x 5 pen (x 4..6, y 4..8) whose middle row y = 6 is all `block`ed.
    template<typename TBlock>
    std::optional<Direction> StepAcrossAWall(TBlock&& block)
    {
        FakeEnclosureMapView view(12, 12);
        view.fenceRect({ 4, 4 }, { 6, 8 });
        EnclosureRegistry registry;
        const auto id = registry.createForRegion(view, { 5, 4 });
        if (!id.has_value())
        {
            ADD_FAILURE() << "pen not detected";
            return std::nullopt;
        }
        // Laid after the pen is registered: low track inside a pen fails detection (trackInside), but pathing reads
        // the live map.
        for (int32_t x = 4; x <= 6; x++)
            block(view, TileCoordsXY{ x, 6 });
        return NextStepToward(*registry.get(*id), view, { 5, 4 }, { 5, 8 });
    }
} // namespace

// M18 review P1-C: a row of track supports across a pen must not cut an animal off from food or water.
TEST(ZooAnimalRoute, SqueezesPastFootingsThatWallOffTheGoal)
{
    const auto step = StepAcrossAWall([](FakeEnclosureMapView& view, const TileCoordsXY& tile) { view.footing(tile); });
    ASSERT_TRUE(step.has_value());
    EXPECT_EQ(*step, kNorth); // straight on, toward y 8
}

// Track too low to walk under still walls the goal off: the animal never stands on it.
TEST(ZooAnimalRoute, LowTrackStillWallsOffTheGoal)
{
    EXPECT_FALSE(
        StepAcrossAWall([](FakeEnclosureMapView& view, const TileCoordsXY& tile) { view.track(tile); }).has_value());
}
