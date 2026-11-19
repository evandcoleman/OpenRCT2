/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M19 step 2: the pen build rules as pure functions of a fake map.

#include "FakeEnclosureMapView.h"

#include <gtest/gtest.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/zoo/enclosure/PenBuildCheck.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr TileCoordsXY kPenFrom{ 2, 2 };
    constexpr TileCoordsXY kPenTo{ 5, 5 };
    constexpr TileCoordsXY kInside{ 3, 3 };
    constexpr TileCoordsXY kOutside{ 8, 8 };

    FakeEnclosureMapView fencedPen()
    {
        FakeEnclosureMapView view(12, 12);
        view.fenceRect(kPenFrom, kPenTo);
        return view;
    }
} // namespace

TEST(ZooPenBuildCheck, LowTrackInAPenIsRefused)
{
    const auto view = fencedPen();
    const auto below = view.trackClearanceZ(kInside) - 1;
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::track, kInside, below), STR_ZOO_TRACK_TOO_LOW_IN_PEN);
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::track, kInside, kFakeGroundZ), STR_ZOO_TRACK_TOO_LOW_IN_PEN);
}

TEST(ZooPenBuildCheck, TrackAtTheClearanceHeightPasses)
{
    const auto view = fencedPen();
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::track, kInside, view.trackClearanceZ(kInside)), kStringIdNone);
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::track, kInside, view.trackClearanceZ(kInside) + 32), kStringIdNone);
}

TEST(ZooPenBuildCheck, AnythingOutsideAClosedRingPasses)
{
    const auto view = fencedPen();
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::track, kOutside, kFakeGroundZ), kStringIdNone);
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::maze, kOutside, kFakeGroundZ), kStringIdNone);
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::entrance, kOutside, kFakeGroundZ), kStringIdNone);
}

TEST(ZooPenBuildCheck, AnOpenRingIsNotAPen)
{
    auto view = fencedPen();
    view.clearWalls({ 2, 3 }); // a gap in the west fence
    EXPECT_FALSE(IsInPen(view, kInside));
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::track, kInside, kFakeGroundZ), kStringIdNone);
}

TEST(ZooPenBuildCheck, ARingWithAFootpathInsideIsNotAPen)
{
    auto view = fencedPen();
    view.path({ 4, 4 });
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::track, kInside, kFakeGroundZ), kStringIdNone)
        << "the detector would never make this a pen, so nothing breaks";
}

TEST(ZooPenBuildCheck, ARingBiggerThanTheEnclosureCapIsNotAPen)
{
    FakeEnclosureMapView view(40, 40);
    view.fenceRect({ 2, 2 }, { 36, 36 }); // 35 x 35 = 1225 tiles
    EXPECT_FALSE(IsInPen(view, { 10, 10 }));
}

TEST(ZooPenBuildCheck, RideTrackAlreadyInTheRingStillLeavesAPen)
{
    auto view = fencedPen();
    view.track({ 4, 3 }).entrance({ 4, 4 });
    EXPECT_TRUE(IsInPen(view, kInside)) << "the ring is a pen but for its ride parts";
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::track, { 3, 4 }, kFakeGroundZ), STR_ZOO_TRACK_TOO_LOW_IN_PEN);
}

TEST(ZooPenBuildCheck, EntrancesAndMazesAreRefusedAtAnyHeight)
{
    const auto view = fencedPen();
    const auto high = view.trackClearanceZ(kInside) + 160;
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::entrance, kInside, kFakeGroundZ), STR_ZOO_ENTRANCE_IN_PEN);
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::entrance, kInside, high), STR_ZOO_ENTRANCE_IN_PEN);
    EXPECT_EQ(RefuseBuildInPen(view, BuildKind::maze, kInside, kFakeGroundZ), STR_ZOO_MAZE_IN_PEN);
}

TEST(ZooPenBuildCheck, FootingsInAPenAreFlagged)
{
    auto view = fencedPen();
    view.footing({ 4, 4 });
    EXPECT_TRUE(IsFootingInPen(view, { 4, 4 }));
    EXPECT_FALSE(IsFootingInPen(view, kInside)) << "a tile beside a footing";
}

TEST(ZooPenBuildCheck, AFootingOutsideAnyPenIsNotFlagged)
{
    auto view = fencedPen();
    view.footing(kOutside);
    EXPECT_FALSE(IsFootingInPen(view, kOutside));
}
