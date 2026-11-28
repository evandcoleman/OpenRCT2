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
#include <openrct2/zoo/enclosure/MoatEdge.h>
#include <openrct2/zoo/welfare/Habitat.h>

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

// M26 B2 (D-3737, D-3741): moats close an edge in a second pass that runs only when the walls alone do not.
namespace
{
    constexpr int32_t kMoatStep = 2 * kCoordsZStep;

    // A 3x3 pen at (3,3)..(5,5) fenced on three sides; the south edge (toward y = 2) has no wall.
    FakeEnclosureMapView Horseshoe()
    {
        FakeEnclosureMapView view(10, 10);
        for (int32_t y = 3; y <= 5; y++)
            view.wall({ 3, y }, kWest).wall({ 5, y }, kEast);
        for (int32_t x = 3; x <= 5; x++)
            view.wall({ x, 5 }, kNorth);
        return view;
    }

    void DigTrench(FakeEnclosureMapView& view)
    {
        for (int32_t x = 3; x <= 5; x++)
            view.height({ x, 2 }, kFakeGroundZ - 2 * kMoatStep);
    }

    void FloodStrip(FakeEnclosureMapView& view)
    {
        for (int32_t x = 3; x <= 5; x++)
            view.water({ x, 2 }, kDeepWaterDepthZ);
    }

    DetectorOptions WithMoats(MoatMode mode)
    {
        DetectorOptions options;
        options.moats = mode;
        return options;
    }
} // namespace

TEST(ZooEnclosureDetector, AFenceHorseshoeClosedByADryMoat)
{
    auto view = Horseshoe();
    DigTrench(view);

    const auto result = DetectRegion(view, { 4, 4 });

    EXPECT_TRUE(result.enclosed);
    EXPECT_EQ(result.tiles, Rect({ 3, 3 }, { 5, 5 }));
    EXPECT_FALSE(DetectRegion(view, { 4, 4 }, WithMoats(MoatMode::off)).enclosed) << "walls alone leave it open";
}

TEST(ZooEnclosureDetector, AFenceHorseshoeClosedByAWaterMoat)
{
    auto view = Horseshoe();
    FloodStrip(view);

    const auto result = DetectRegion(view, { 4, 4 });

    EXPECT_TRUE(result.enclosed);
    EXPECT_EQ(result.tiles, Rect({ 3, 3 }, { 5, 5 }));
}

TEST(ZooEnclosureDetector, AWallClosedPenIgnoresAnInteriorCliff)
{
    FakeEnclosureMapView view(10, 10);
    view.fenceRect({ 3, 3 }, { 5, 5 });
    view.height({ 4, 4 }, kFakeGroundZ - 2 * kMoatStep).water({ 5, 4 }, kDeepWaterDepthZ);

    const auto withMoats = DetectRegion(view, { 3, 3 });

    EXPECT_TRUE(withMoats.enclosed);
    EXPECT_EQ(withMoats.tiles, Rect({ 3, 3 }, { 5, 5 })) << "the pit and the pool stay in the region";
    EXPECT_EQ(withMoats, DetectRegion(view, { 3, 3 }, WithMoats(MoatMode::off))) << "byte for byte what walls alone give";
}

TEST(ZooEnclosureDetector, ASwimmerLeaksThroughAWaterMoat)
{
    auto water = Horseshoe();
    FloodStrip(water);
    auto dry = Horseshoe();
    DigTrench(dry);

    EXPECT_FALSE(DetectRegion(water, { 4, 4 }, WithMoats(MoatMode::blockDryOnly)).enclosed);
    EXPECT_TRUE(DetectRegion(dry, { 4, 4 }, WithMoats(MoatMode::blockDryOnly)).enclosed) << "a dry moat holds a swimmer";
}

TEST(ZooEnclosureDetector, AMoatPenIsNotAnAviary)
{
    FakeEnclosureMapView view(10, 10);
    for (int32_t y = 3; y <= 5; y++)
        view.wall({ 3, y }, kWest, 0, 1, false, BarrierClass::net).wall({ 5, y }, kEast, 0, 1, false, BarrierClass::net);
    for (int32_t x = 3; x <= 5; x++)
        view.wall({ x, 5 }, kNorth, 0, 1, false, BarrierClass::net);
    DigTrench(view);

    const auto result = DetectRegion(view, { 4, 4 });

    ASSERT_TRUE(result.enclosed);
    EXPECT_EQ(result.kind, ExhibitKind::pen) << "net on three sides and a moat is not all net";
}

TEST(ZooEnclosureDetector, AMoatBesideGlassIsAWaterExhibit)
{
    auto view = Horseshoe();
    view.wall({ 3, 3 }, kWest, 0, 1, false, BarrierClass::glass);
    DigTrench(view);

    const auto result = DetectRegion(view, { 4, 4 });

    ASSERT_TRUE(result.enclosed);
    EXPECT_EQ(result.kind, ExhibitKind::water) << "the existing rule: a pane and no net";
}

TEST(ZooEnclosureDetector, ProvablyOpenAgreesWithTheMoatPass)
{
    const auto expectAgreement = [](const FakeEnclosureMapView& view, MoatMode mode) {
        const auto options = WithMoats(mode);
        for (int32_t y = 0; y < 10; y++)
            for (int32_t x = 0; x < 10; x++)
                if (ProvablyOpen(view, { x, y }, options))
                    EXPECT_FALSE(DetectRegion(view, { x, y }, options).enclosed) << "(" << x << "," << y << ")";
    };
    auto trench = Horseshoe();
    DigTrench(trench);
    auto water = Horseshoe();
    FloodStrip(water);
    auto gapped = Horseshoe();
    DigTrench(gapped);
    gapped.height({ 4, 2 }, kFakeGroundZ); // a ramp across the trench

    for (const auto mode : { MoatMode::off, MoatMode::blockAll, MoatMode::blockDryOnly })
        for (const auto* view : { &trench, &water, &gapped })
            expectAgreement(*view, mode);
    EXPECT_FALSE(ProvablyOpen(trench, { 4, 4 })) << "a seed the moat pass encloses is never provably open";
    EXPECT_TRUE(ProvablyOpen(gapped, { 4, 4 })) << "the ramp leaks, and a straight line proves it";
}

// M26 B5 (D-3740): a footpath past a moat views across it. The pen is Horseshoe(): (3,3)..(5,5), its moat the y = 2 row.
namespace
{
    bool HasViewFrom(const RegionResult& result, const TileCoordsXY& pathTile)
    {
        return std::any_of(result.viewEdges.begin(), result.viewEdges.end(), [&](const ViewEdge& edge) {
            return edge.pathTile.x == pathTile.x && edge.pathTile.y == pathTile.y;
        });
    }

    // A moat `width` tiles wide (rows y = 2 down to 3 - width) across the open side, and nothing else beside the pen.
    FakeEnclosureMapView WideMoat(MoatKind kind, int32_t width)
    {
        auto view = Horseshoe();
        for (int32_t row = 0; row < width; row++)
            for (int32_t x = 3; x <= 5; x++)
            {
                if (kind == MoatKind::dry)
                    view.height({ x, 2 - row }, kFakeGroundZ - 2 * kMoatStep);
                else
                    view.water({ x, 2 - row }, kDeepWaterDepthZ);
            }
        return view;
    }
} // namespace

TEST(ZooEnclosureDetector, APathPastADryMoatViewsAcrossIt)
{
    auto view = WideMoat(MoatKind::dry, 1);
    view.path({ 4, 1 }); // the far bank: one moat tile away

    const auto result = DetectRegion(view, { 4, 4 });

    ASSERT_TRUE(result.enclosed);
    ASSERT_EQ(result.viewEdges.size(), 1u);
    EXPECT_EQ(result.viewEdges.front().pathTile, TileCoordsXYZ(4, 1, kFakeGroundZ / kCoordsZStep));
    EXPECT_EQ(result.viewEdges.front().edge, kNorth) << "the path's +y edge faces the pen";
}

TEST(ZooEnclosureDetector, APathPastAWaterMoatTwoTilesWideViewsAcrossIt)
{
    auto view = WideMoat(MoatKind::water, 2);
    view.path({ 3, 0 }).path({ 5, 0 });

    const auto result = DetectRegion(view, { 4, 4 });

    ASSERT_TRUE(result.enclosed);
    EXPECT_TRUE(HasViewFrom(result, { 3, 0 }));
    EXPECT_TRUE(HasViewFrom(result, { 5, 0 }));
    EXPECT_FALSE(HasViewFrom(result, { 4, 0 }));
    EXPECT_EQ(result.viewEdges.size(), 2u);
}

TEST(ZooEnclosureDetector, AMoatWiderThanTheReachHasNoView)
{
    // A pen at (3,6)..(5,8), open to the south, with a trench three tiles wide (y = 5..3) and a path just past it (y = 2).
    FakeEnclosureMapView view(10, 10);
    for (int32_t y = 6; y <= 8; y++)
        view.wall({ 3, y }, kWest).wall({ 5, y }, kEast);
    for (int32_t x = 3; x <= 5; x++)
    {
        view.wall({ x, 8 }, kNorth);
        for (int32_t y = 3; y <= 5; y++)
            view.height({ x, y }, kFakeGroundZ - 2 * kMoatStep);
    }
    view.path({ 4, 2 });
    ASSERT_EQ(kMoatViewReach, 2);

    const auto result = DetectRegion(view, { 4, 7 });

    EXPECT_TRUE(result.enclosed);
    EXPECT_TRUE(result.viewEdges.empty());
}

TEST(ZooEnclosureDetector, APathBesideTheMoatsPenEdgeAcrossNothingIsNotAMoatView)
{
    auto view = Horseshoe();
    DigTrench(view);
    view.path({ 4, 2 }); // in the trench: adjacent to the pen, so an ordinary view edge, once

    const auto result = DetectRegion(view, { 4, 4 });

    ASSERT_TRUE(result.enclosed);
    EXPECT_EQ(result.viewEdges.size(), 1u);
}

TEST(ZooEnclosureDetector, AWalledEdgeHasNoMoatView)
{
    auto view = WideMoat(MoatKind::dry, 1);
    for (int32_t x = 3; x <= 5; x++)
        view.wall({ x, 3 }, kSouth);
    view.path({ 4, 1 });

    // Walls alone close the pen now, so the moat is never consulted: its views are not collected either.
    const auto result = DetectRegion(view, { 4, 4 });

    ASSERT_TRUE(result.enclosed);
    EXPECT_TRUE(result.viewEdges.empty());
}

TEST(ZooEnclosureDetector, AMoatViewIsNeverAGate)
{
    auto view = WideMoat(MoatKind::dry, 1);
    view.path({ 4, 1 });

    const auto result = DetectRegion(view, { 4, 4 });

    ASSERT_EQ(result.viewEdges.size(), 1u);
    EXPECT_TRUE(result.gates.empty());
}

// Review fix (D-3737): a deep pool inside a moat-closed pen is part of the pen, wherever the flood starts.
TEST(ZooEnclosureDetector, APoolInsideAMoatPenIsInTheRegionSeededFromLandOrFromThePool)
{
    auto view = Horseshoe();
    FloodStrip(view);
    view.water({ 4, 4 }, kDeepWaterDepthZ);

    const auto fromLand = DetectRegion(view, { 3, 3 });
    const auto fromPool = DetectRegion(view, { 4, 4 });

    ASSERT_TRUE(fromLand.enclosed);
    EXPECT_EQ(fromLand.tiles, Rect({ 3, 3 }, { 5, 5 })) << "the pool is in";
    EXPECT_EQ(fromPool, fromLand) << "one region whatever the seed";
}

TEST(ZooEnclosureDetector, APoolThatMeetsTheMoatIsPartOfTheMoatNotThePen)
{
    auto view = Horseshoe();
    FloodStrip(view);
    view.water({ 4, 3 }, kDeepWaterDepthZ); // touches the moat strip at (4,2)

    const auto fromLand = DetectRegion(view, { 3, 3 });

    ASSERT_TRUE(fromLand.enclosed);
    EXPECT_EQ(fromLand.tiles.size(), 8u) << "the water that leads out to the moat stays out of the pen";
}
