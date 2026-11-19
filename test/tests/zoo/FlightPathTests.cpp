/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <algorithm>
#include <cstdlib>
#include <gtest/gtest.h>
#include <openrct2/zoo/entity/FlightPath.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;

namespace
{
    constexpr int32_t kGroundZ = 224;
    constexpr int32_t kCeiling = kGroundZ + kAviaryCeilingRise;
    constexpr uint32_t kSpeedQ16 = 2u << 16; // two world units a tick

    FlightPlan Plan(CoordsXYZ from, CoordsXYZ to)
    {
        return PlanFlight(from, to, kSpeedQ16, kCeiling);
    }
} // namespace

TEST(ZooFlightPath, StartsAtTheOriginAndLandsExactlyOnTheTarget)
{
    const CoordsXYZ from{ 5 * 32 + 16, 6 * 32 + 16, kGroundZ + 40 };
    const CoordsXYZ to{ 9 * 32 + 16, 4 * 32 + 16, kGroundZ + 24 };
    const auto plan = Plan(from, to);
    EXPECT_EQ(FlightPosition(plan, 0), from);
    EXPECT_EQ(FlightPosition(plan, plan.steps), to) << "the last tick lands exactly on the perch";
}

TEST(ZooFlightPath, NeverMovesFasterThanTheGaitOrClimbsFasterThanABirdMay)
{
    const CoordsXYZ from{ 5 * 32 + 16, 5 * 32 + 16, kGroundZ };
    const CoordsXYZ to{ 9 * 32 + 16, 8 * 32 + 16, kGroundZ + 48 };
    const auto plan = Plan(from, to);
    ASSERT_GT(plan.steps, 1u);
    auto previous = FlightPosition(plan, 0);
    for (uint32_t step = 1; step <= plan.steps; step++)
    {
        const auto next = FlightPosition(plan, step);
        EXPECT_LE(std::abs(next.x - previous.x) + std::abs(next.y - previous.y), 2 * 2 + 2) << "step " << step;
        EXPECT_LE(std::abs(next.z - previous.z), kMaxFlightZStep) << "step " << step;
        previous = next;
    }
}

TEST(ZooFlightPath, ArcsUpBetweenPerchesButStaysUnderTheCeiling)
{
    const CoordsXYZ from{ 5 * 32 + 16, 5 * 32 + 16, kGroundZ + 80 };
    const CoordsXYZ to{ 9 * 32 + 16, 5 * 32 + 16, kGroundZ + 80 };
    const auto plan = Plan(from, to);
    int32_t highest = 0;
    for (uint32_t step = 0; step <= plan.steps; step++)
    {
        const auto z = FlightPosition(plan, step).z;
        highest = std::max(highest, z);
        EXPECT_LE(z, kCeiling) << "step " << step;
    }
    EXPECT_GT(highest, from.z) << "it rises over the middle of the leg";
}

TEST(ZooFlightPath, ProgressIsMonotoneAlongTheLeg)
{
    const CoordsXYZ from{ 5 * 32 + 16, 5 * 32 + 16, kGroundZ };
    const CoordsXYZ to{ 9 * 32 + 16, 5 * 32 + 16, kGroundZ };
    const auto plan = Plan(from, to);
    int32_t lastX = from.x;
    for (uint32_t step = 0; step <= plan.steps; step++)
    {
        const auto x = FlightPosition(plan, step).x;
        EXPECT_GE(x, lastX);
        lastX = x;
    }
}

TEST(ZooFlightPath, AClimbOnTheSpotTakesTheMinimumTicksSoNoTickJumps)
{
    const CoordsXYZ from{ 5 * 32 + 16, 5 * 32 + 16, kGroundZ + 40 };
    const CoordsXYZ to{ 5 * 32 + 16, 5 * 32 + 16, kGroundZ };
    const auto plan = Plan(from, to);
    EXPECT_GE(plan.steps, kMinFlightSteps);
    auto previous = FlightPosition(plan, 0);
    for (uint32_t step = 1; step <= plan.steps; step++)
    {
        const auto next = FlightPosition(plan, step);
        EXPECT_LE(std::abs(next.z - previous.z), kMaxFlightZStep);
        previous = next;
    }
}
