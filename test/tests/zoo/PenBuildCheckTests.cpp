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
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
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

    // An animal stands in the ring: the evidence that makes a fenced area a pen.
    PenEvidence animalInside()
    {
        return { .registered = {}, .looseAnimals = { kInside } };
    }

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
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::track, kInside, below), STR_ZOO_TRACK_TOO_LOW_IN_PEN);
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::track, kInside, kFakeGroundZ), STR_ZOO_TRACK_TOO_LOW_IN_PEN);
}

TEST(ZooPenBuildCheck, TrackAtTheClearanceHeightPasses)
{
    const auto view = fencedPen();
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::track, kInside, view.trackClearanceZ(kInside)), kStringIdNone);
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::track, kInside, view.trackClearanceZ(kInside) + 32), kStringIdNone);
}

TEST(ZooPenBuildCheck, AnythingOutsideAClosedRingPasses)
{
    const auto view = fencedPen();
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::track, kOutside, kFakeGroundZ), kStringIdNone);
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::maze, kOutside, kFakeGroundZ), kStringIdNone);
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::entrance, kOutside, kFakeGroundZ), kStringIdNone);
}

TEST(ZooPenBuildCheck, AnOpenRingIsNotAPen)
{
    auto view = fencedPen();
    view.clearWalls({ 2, 3 }); // a gap in the west fence
    EXPECT_FALSE(IsInPen(view, animalInside(), kInside));
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::track, kInside, kFakeGroundZ), kStringIdNone);
}

TEST(ZooPenBuildCheck, ARingWithAFootpathInsideIsNotAPen)
{
    auto view = fencedPen();
    view.path({ 4, 4 });
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::track, kInside, kFakeGroundZ), kStringIdNone)
        << "the detector would never make this a pen, so nothing breaks";
}

TEST(ZooPenBuildCheck, ARingBiggerThanTheEnclosureCapIsNotAPen)
{
    FakeEnclosureMapView view(40, 40);
    view.fenceRect({ 2, 2 }, { 36, 36 }); // 35 x 35 = 1225 tiles
    EXPECT_FALSE(IsInPen(view, animalInside(), { 10, 10 }));
}

TEST(ZooPenBuildCheck, RideTrackAlreadyInTheRingStillLeavesAPen)
{
    auto view = fencedPen();
    view.track({ 4, 3 }).entrance({ 4, 4 });
    EXPECT_TRUE(IsInPen(view, animalInside(), kInside)) << "the ring is a pen but for its ride parts";
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::track, { 3, 4 }, kFakeGroundZ), STR_ZOO_TRACK_TOO_LOW_IN_PEN);
}

TEST(ZooPenBuildCheck, EntrancesAndMazesAreRefusedAtAnyHeight)
{
    const auto view = fencedPen();
    const auto high = view.trackClearanceZ(kInside) + 160;
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::entrance, kInside, kFakeGroundZ), STR_ZOO_ENTRANCE_IN_PEN);
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::entrance, kInside, high), STR_ZOO_ENTRANCE_IN_PEN);
    EXPECT_EQ(RefuseBuildInPen(view, animalInside(), BuildKind::maze, kInside, kFakeGroundZ), STR_ZOO_MAZE_IN_PEN);
}

TEST(ZooPenBuildCheck, FootingsInAPenAreFlagged)
{
    auto view = fencedPen();
    view.footing({ 4, 4 });
    EXPECT_TRUE(IsFootingInPen(view, animalInside(), { 4, 4 }));
    EXPECT_FALSE(IsFootingInPen(view, animalInside(), kInside)) << "a tile beside a footing";
}

TEST(ZooPenBuildCheck, AFootingOutsideAnyPenIsNotFlagged)
{
    auto view = fencedPen();
    view.footing(kOutside);
    EXPECT_FALSE(IsFootingInPen(view, animalInside(), kOutside));
}

// M19 review P1: a decorative fence ring (any RCT2 wall has barrier strength) around a flat ride is not a pen.
TEST(ZooPenBuildCheck, ARingWithNoAnimalIsAFenceNotAPen)
{
    const auto view = fencedPen();
    const PenEvidence none;
    EXPECT_FALSE(IsInPen(view, none, kInside));
    EXPECT_EQ(RefuseBuildInPen(view, none, BuildKind::track, kInside, kFakeGroundZ), kStringIdNone);
    EXPECT_EQ(RefuseBuildInPen(view, none, BuildKind::maze, kInside, kFakeGroundZ), kStringIdNone);
    EXPECT_EQ(RefuseBuildInPen(view, none, BuildKind::entrance, kInside, kFakeGroundZ), kStringIdNone);
}

TEST(ZooPenBuildCheck, ARingHoldingAnAnimalIsAPen)
{
    const auto view = fencedPen();
    EXPECT_TRUE(IsInPen(view, { .registered = {}, .looseAnimals = { { 4, 4 } } }, kInside));
}

TEST(ZooPenBuildCheck, AnAnimalOutsideTheRingDoesNotMakeItAPen)
{
    const auto view = fencedPen();
    EXPECT_FALSE(IsInPen(view, { .registered = {}, .looseAnimals = { kOutside } }, kInside));
}

TEST(ZooPenBuildCheck, ARegisteredPenIsAPenWhetherOrNotAnimalsAreLoose)
{
    const auto view = fencedPen();
    const PenEvidence registered{ .registered = [](const TileCoordsXY& tile) { return tile.x >= 2 && tile.x <= 5 && tile.y >= 2 && tile.y <= 5; },
                                  .looseAnimals = {} };
    EXPECT_TRUE(IsInPen(view, registered, kInside));
    EXPECT_FALSE(IsInPen(view, registered, kOutside));
}

// The cheap probe a ghost update runs before it floods (M19 review P1 perf): a tile it rules out is never a region.
TEST(ZooPenBuildCheck, ATileInTheOpenIsRuledOutWithoutAFlood)
{
    const auto view = fencedPen();
    EXPECT_TRUE(ProvablyOpen(view, kOutside));
}

TEST(ZooPenBuildCheck, ATileInsideAClosedRingIsNotRuledOut)
{
    const auto view = fencedPen();
    EXPECT_FALSE(ProvablyOpen(view, kInside));
}

TEST(ZooPenBuildCheck, TheProbeNeverRulesOutATileTheFloodWouldEnclose)
{
    auto view = fencedPen();
    view.clearWalls({ 2, 3 });
    for (int32_t y = 0; y < 12; y++)
        for (int32_t x = 0; x < 12; x++)
            if (ProvablyOpen(view, { x, y }))
                EXPECT_FALSE(DetectRegion(view, { x, y }).enclosed) << x << "," << y;
    const auto closed = fencedPen();
    for (int32_t y = 0; y < 12; y++)
        for (int32_t x = 0; x < 12; x++)
            if (ProvablyOpen(closed, { x, y }))
                EXPECT_FALSE(DetectRegion(closed, { x, y }).enclosed) << x << "," << y;
}
