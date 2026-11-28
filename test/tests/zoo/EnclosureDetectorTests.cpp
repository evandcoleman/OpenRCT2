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
#include <openrct2/zoo/enclosure/EnclosureDetector.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    std::vector<TileCoordsXY> Rect(const TileCoordsXY& lo, const TileCoordsXY& hi)
    {
        std::vector<TileCoordsXY> tiles;
        for (int32_t y = lo.y; y <= hi.y; y++)
            for (int32_t x = lo.x; x <= hi.x; x++)
                tiles.emplace_back(x, y);
        return tiles;
    }
} // namespace

TEST(ZooEnclosureDetector, ClosedRingIsEnclosed)
{
    FakeEnclosureMapView view(10, 10);
    view.fenceRect({ 3, 3 }, { 5, 5 });

    auto result = DetectRegion(view, { 4, 4 });

    EXPECT_TRUE(result.enclosed);
    EXPECT_EQ(result.reason, RegionReason::enclosed);
    EXPECT_EQ(result.tiles, Rect({ 3, 3 }, { 5, 5 }));
}

TEST(ZooEnclosureDetector, MissingEdgeLeaks)
{
    FakeEnclosureMapView view(10, 10);
    // Ring with the east edge of (5,4) left open.
    for (int32_t y = 3; y <= 5; y++)
        view.wall({ 3, y }, kWest);
    view.wall({ 5, 3 }, kEast).wall({ 5, 5 }, kEast);
    for (int32_t x = 3; x <= 5; x++)
        view.wall({ x, 3 }, kSouth).wall({ x, 5 }, kNorth);

    auto result = DetectRegion(view, { 4, 4 });

    EXPECT_FALSE(result.enclosed);
    EXPECT_EQ(result.reason, RegionReason::leak);
    EXPECT_TRUE(result.tiles.empty());
}

TEST(ZooEnclosureDetector, WallOnNeighbourReverseEdgeStillBlocks)
{
    FakeEnclosureMapView view(10, 10);
    // Same ring, but every wall is stored on the outside tile, facing in.
    for (int32_t y = 3; y <= 5; y++)
        view.wall({ 2, y }, kEast).wall({ 6, y }, kWest);
    for (int32_t x = 3; x <= 5; x++)
        view.wall({ x, 2 }, kNorth).wall({ x, 6 }, kSouth);

    auto result = DetectRegion(view, { 4, 4 });

    EXPECT_TRUE(result.enclosed);
    EXPECT_EQ(result.tiles.size(), 9u);
}

TEST(ZooEnclosureDetector, WallAboveGroundBandDoesNotBlock)
{
    FakeEnclosureMapView view(10, 10);
    for (int32_t y = 3; y <= 5; y++)
        view.wall({ 3, y }, kWest).wall({ 5, y }, kEast);
    view.wall({ 3, 3 }, kSouth).wall({ 4, 3 }, kSouth).wall({ 5, 3 }, kSouth);
    // North side floats high above the ground: animals walk underneath.
    for (int32_t x = 3; x <= 5; x++)
        view.wall({ x, 5 }, kNorth, 8 * kCoordsZStep);

    auto result = DetectRegion(view, { 4, 4 });

    EXPECT_FALSE(result.enclosed);
    EXPECT_EQ(result.reason, RegionReason::leak);
}

TEST(ZooEnclosureDetector, PathInsideIsNotEnclosed)
{
    FakeEnclosureMapView view(10, 10);
    view.fenceRect({ 3, 3 }, { 5, 5 }).path({ 5, 5 });

    auto result = DetectRegion(view, { 4, 4 });

    EXPECT_FALSE(result.enclosed);
    EXPECT_EQ(result.reason, RegionReason::pathInside);
}

TEST(ZooEnclosureDetector, TrackOrEntranceInsideIsNotEnclosed)
{
    FakeEnclosureMapView track(10, 10);
    track.fenceRect({ 3, 3 }, { 5, 5 }).track({ 3, 4 });
    EXPECT_EQ(DetectRegion(track, { 4, 4 }).reason, RegionReason::trackInside);

    FakeEnclosureMapView entrance(10, 10);
    entrance.fenceRect({ 3, 3 }, { 5, 5 }).entrance({ 4, 3 });
    EXPECT_EQ(DetectRegion(entrance, { 4, 4 }).reason, RegionReason::entranceInside);
}

TEST(ZooEnclosureDetector, RegionTouchingMapEdgeIsNotEnclosed)
{
    FakeEnclosureMapView view(10, 10);
    // Fenced on three sides; the west side is the map edge itself.
    for (int32_t y = 0; y <= 2; y++)
        view.wall({ 2, y }, kEast);
    for (int32_t x = 0; x <= 2; x++)
        view.wall({ x, 2 }, kNorth);
    for (int32_t x = 0; x <= 2; x++)
        view.wall({ x, 0 }, kSouth);

    auto result = DetectRegion(view, { 1, 1 });

    EXPECT_FALSE(result.enclosed);
    EXPECT_EQ(result.reason, RegionReason::leak);
}

TEST(ZooEnclosureDetector, UnownedLandInsideIsNotEnclosed)
{
    FakeEnclosureMapView view(10, 10);
    view.fenceRect({ 3, 3 }, { 5, 5 }).unowned({ 3, 5 });

    auto result = DetectRegion(view, { 4, 4 });

    EXPECT_FALSE(result.enclosed);
    EXPECT_EQ(result.reason, RegionReason::outsidePark);
}

TEST(ZooEnclosureDetector, ExceedingMaxTilesIsTooLarge)
{
    FakeEnclosureMapView view(20, 20);
    view.fenceRect({ 2, 2 }, { 7, 7 }); // 36 tiles

    DetectorOptions options;
    options.maxTiles = 35;
    auto tooSmallCap = DetectRegion(view, { 4, 4 }, options);
    options.maxTiles = 36;
    auto exactCap = DetectRegion(view, { 4, 4 }, options);

    EXPECT_EQ(tooSmallCap.reason, RegionReason::tooLarge);
    EXPECT_FALSE(tooSmallCap.enclosed);
    EXPECT_TRUE(exactCap.enclosed);
}

TEST(ZooEnclosureDetector, A32By32PenIsEnclosedAndA33By32IsTooLarge)
{
    // M25 (D-3704): the largest pen is exactly the default cap, so one more tile is too many.
    FakeEnclosureMapView atCap(40, 40);
    atCap.fenceRect({ 2, 2 }, { 33, 33 });
    FakeEnclosureMapView overCap(40, 40);
    overCap.fenceRect({ 2, 2 }, { 34, 33 });

    const auto fits = DetectRegion(atCap, { 10, 10 });
    const auto tooBig = DetectRegion(overCap, { 10, 10 });

    EXPECT_TRUE(fits.enclosed);
    EXPECT_EQ(fits.tiles.size(), 32u * 32u);
    EXPECT_FALSE(tooBig.enclosed);
    EXPECT_EQ(tooBig.reason, RegionReason::tooLarge);
}

TEST(ZooEnclosureDetector, LShapedRegion)
{
    // L: column x=3, y=3..6 plus row y=6, x=4..5.
    FakeEnclosureMapView view(10, 10);
    view.wall({ 3, 3 }, kSouth).wall({ 3, 3 }, kWest).wall({ 3, 3 }, kEast);
    view.wall({ 3, 4 }, kWest).wall({ 3, 4 }, kEast);
    view.wall({ 3, 5 }, kWest).wall({ 3, 5 }, kEast);
    view.wall({ 3, 6 }, kWest).wall({ 3, 6 }, kNorth);
    view.wall({ 4, 6 }, kSouth).wall({ 4, 6 }, kNorth);
    view.wall({ 5, 6 }, kSouth).wall({ 5, 6 }, kNorth).wall({ 5, 6 }, kEast);

    auto result = DetectRegion(view, { 5, 6 });

    ASSERT_TRUE(result.enclosed);
    std::vector<TileCoordsXY> expected = { { 3, 3 }, { 3, 4 }, { 3, 5 }, { 3, 6 }, { 4, 6 }, { 5, 6 } };
    EXPECT_EQ(result.tiles, expected);
}

TEST(ZooEnclosureDetector, TwoRegionsSharingOneFenceLineAreDistinct)
{
    FakeEnclosureMapView view(12, 10);
    view.fenceRect({ 2, 3 }, { 7, 5 });
    // Shared divider between x=4 and x=5, stored once on the west half.
    for (int32_t y = 3; y <= 5; y++)
        view.wall({ 4, y }, kEast);

    auto west = DetectRegion(view, { 2, 4 });
    auto east = DetectRegion(view, { 7, 4 });

    ASSERT_TRUE(west.enclosed);
    ASSERT_TRUE(east.enclosed);
    EXPECT_EQ(west.tiles, Rect({ 2, 3 }, { 4, 5 }));
    EXPECT_EQ(east.tiles, Rect({ 5, 3 }, { 7, 5 }));
}

TEST(ZooEnclosureDetector, ViewEdgesListOutsidePathTilesFacingTheFence)
{
    FakeEnclosureMapView view(12, 12);
    view.fenceRect({ 4, 4 }, { 6, 6 });
    // Path along the south side (y=3) running past the corner, and one tile west of (4,5).
    for (int32_t x = 3; x <= 7; x++)
        view.path({ x, 3 });
    view.path({ 3, 5 });
    // A path tile diagonal to the enclosure is not a view edge.
    view.path({ 7, 7 });

    auto result = DetectRegion(view, { 5, 5 });

    ASSERT_TRUE(result.enclosed);
    const int32_t z = kFakeGroundZ / kCoordsZStep;
    std::vector<ViewEdge> expected = {
        { { 4, 3, z }, kNorth },
        { { 5, 3, z }, kNorth },
        { { 6, 3, z }, kNorth },
        { { 3, 5, z }, kEast },
    };
    EXPECT_EQ(result.viewEdges, expected);
}

TEST(ZooEnclosureDetector, IsEdgeBlockedChecksBothSides)
{
    FakeEnclosureMapView view(6, 6);
    view.wall({ 2, 2 }, kEast);

    EXPECT_TRUE(IsEdgeBlocked(view, { 2, 2 }, kEast));
    EXPECT_TRUE(IsEdgeBlocked(view, { 3, 2 }, kWest));
    EXPECT_FALSE(IsEdgeBlocked(view, { 2, 2 }, kNorth));
    EXPECT_FALSE(IsEdgeBlocked(view, { 3, 2 }, kEast));
}

TEST(ZooEnclosureDetector, FenceOnRidgeBlocks)
{
    // Two 3x3 halves (x 2..4 and x 5..7) split by a fence on a ridge: the shared edge is
    // raised on both tiles, so the wall starts one land step above the surface.
    FakeEnclosureMapView view(10, 8);
    view.fenceRect({ 2, 2 }, { 7, 4 });
    for (int32_t y = 2; y <= 4; y++)
        view.raiseEdge({ 4, y }, kEast).raiseEdge({ 5, y }, kWest).wall({ 4, y }, kEast);
    ASSERT_EQ(view.barriers({ 4, 3 }).back().baseZ, kFakeGroundZ + kFakeEdgeRaise);

    EXPECT_TRUE(IsEdgeBlocked(view, { 4, 3 }, kEast));
    EXPECT_TRUE(IsEdgeBlocked(view, { 5, 3 }, kWest));
    auto result = DetectRegion(view, { 3, 3 });
    ASSERT_TRUE(result.enclosed);
    EXPECT_EQ(result.tiles, Rect({ 2, 2 }, { 4, 4 }));
}
