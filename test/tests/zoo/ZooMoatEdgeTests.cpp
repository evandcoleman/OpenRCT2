/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M26 B1 (D-3736): the one-sided moat edge predicate. The pen tile is (4,4) at kFakeGroundZ; its east neighbour (5,4) is
// the far side.

#include "FakeEnclosureMapView.h"

#include <gtest/gtest.h>
#include <openrct2/zoo/enclosure/MoatEdge.h>
#include <openrct2/zoo/welfare/Habitat.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr TileCoordsXY kPen{ 4, 4 };
    constexpr TileCoordsXY kFar{ 5, 4 };
    constexpr int32_t kStep = 2 * kCoordsZStep; // one land step
} // namespace

TEST(ZooMoatEdge, ATwoStepDropIsADryMoat)
{
    FakeEnclosureMapView view(10, 10);
    view.height(kFar, kFakeGroundZ - 2 * kStep);

    EXPECT_EQ(MoatOnEdge(view, kPen, kEast), MoatKind::dry);
}

TEST(ZooMoatEdge, AOneStepDropIsNot)
{
    FakeEnclosureMapView view(10, 10);
    view.height(kFar, kFakeGroundZ - kStep);

    EXPECT_EQ(MoatOnEdge(view, kPen, kEast), std::nullopt);
}

TEST(ZooMoatEdge, TheFarSideOfTheDropIsNotAMoatEdge)
{
    FakeEnclosureMapView view(10, 10);
    view.height(kFar, kFakeGroundZ - 2 * kStep);

    // From the trench looking up at the pen: the rule is one-sided (D-3737).
    EXPECT_EQ(MoatOnEdge(view, kFar, kWest), std::nullopt);
}

TEST(ZooMoatEdge, ASlopedPenEdgeUsesItsLowerCorner)
{
    FakeEnclosureMapView view(10, 10);
    // The pen edge's corners stand at 0 and +1 step; the far tile is one step down. Its lower corner drops one step.
    view.slopeEdge(kPen, kEast).height(kFar, kFakeGroundZ - kStep);

    EXPECT_EQ(MoatOnEdge(view, kPen, kEast), std::nullopt);
}

TEST(ZooMoatEdge, ASlopedFarEdgeUsesItsHigherCorner)
{
    FakeEnclosureMapView view(10, 10);
    // The far tile is two steps down but its edge climbs one step toward the pen: the drop is one step at the near corner.
    view.height(kFar, kFakeGroundZ - 2 * kStep).slopeEdge(kFar, kWest);

    EXPECT_EQ(MoatOnEdge(view, kPen, kEast), std::nullopt);
}

TEST(ZooMoatEdge, ARaisedPenEdgeCountsFromItsRaisedCorners)
{
    FakeEnclosureMapView view(10, 10);
    // Both pen corners are one step up and the far tile one step down: two steps.
    view.raiseEdge(kPen, kEast).height(kFar, kFakeGroundZ - kStep);

    EXPECT_EQ(MoatOnEdge(view, kPen, kEast), MoatKind::dry);
}

TEST(ZooMoatEdge, DeepWaterIsAWaterMoat)
{
    FakeEnclosureMapView view(10, 10);
    view.water(kFar, kDeepWaterDepthZ);

    EXPECT_EQ(MoatOnEdge(view, kPen, kEast), MoatKind::water);
}

TEST(ZooMoatEdge, ShallowWaterIsNot)
{
    FakeEnclosureMapView view(10, 10);
    view.water(kFar, kDeepWaterDepthZ - kCoordsZStep);

    EXPECT_EQ(MoatOnEdge(view, kPen, kEast), std::nullopt);
}

TEST(ZooMoatEdge, DeepWaterBesideDeepWaterIsNot)
{
    FakeEnclosureMapView view(10, 10);
    view.water(kPen, kDeepWaterDepthZ).water(kFar, kDeepWaterDepthZ);

    EXPECT_EQ(MoatOnEdge(view, kPen, kEast), std::nullopt);
}

TEST(ZooMoatEdge, AFloodedTrenchIsAWaterMoatNotADryOne)
{
    FakeEnclosureMapView view(10, 10);
    view.height(kFar, kFakeGroundZ - 3 * kStep).water(kFar, 3 * kStep);

    EXPECT_EQ(MoatOnEdge(view, kPen, kEast), MoatKind::water);
}

TEST(ZooMoatEdge, TheMapEdgeIsNotAMoat)
{
    FakeEnclosureMapView view(10, 10);

    EXPECT_EQ(MoatOnEdge(view, { 0, 4 }, kWest), std::nullopt);
}
