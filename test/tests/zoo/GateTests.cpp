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

// M5 gates (D-1407): a door wall on the fence holds animals in and lets keepers through from the path.
namespace
{
    constexpr TileCoordsXY kInside{ 4, 5 };
    constexpr TileCoordsXY kOutside{ 3, 5 };

    FakeEnclosureMapView GatedPen()
    {
        FakeEnclosureMapView map(16, 16);
        map.fenceRect({ 4, 4 }, { 6, 6 }).gate(kInside, kWest).path(kOutside);
        return map;
    }
} // namespace

TEST(ZooGate, AGateKeepsThePenClosedAndOpensOntoThePath)
{
    const auto map = GatedPen();
    const auto region = DetectRegion(map, { 5, 5 });
    ASSERT_TRUE(region.enclosed);
    const std::vector<ViewEdge> expected{ { TileCoordsXYZ{ kOutside, kFakeGroundZ / kCoordsZStep }, kEast } };
    EXPECT_EQ(region.gates, expected);
    // Still a view edge: guests look through the gate.
    EXPECT_NE(std::find(region.viewEdges.begin(), region.viewEdges.end(), expected.front()), region.viewEdges.end());
}

TEST(ZooGate, AGateWithoutAPathOutsideIsNoWayIn)
{
    FakeEnclosureMapView map(16, 16);
    map.fenceRect({ 4, 4 }, { 6, 6 }).gate(kInside, kWest);
    const auto region = DetectRegion(map, { 5, 5 });
    EXPECT_TRUE(region.enclosed);
    EXPECT_TRUE(region.gates.empty());
}

TEST(ZooGate, PlainFencesAndBlockedGatesAreNotGates)
{
    FakeEnclosureMapView plain(16, 16);
    plain.fenceRect({ 4, 4 }, { 6, 6 }).path(kOutside);
    EXPECT_TRUE(DetectRegion(plain, { 5, 5 }).gates.empty());

    // A fence panel on the path's side of the same edge blocks the gate.
    auto blocked = GatedPen();
    blocked.wall(kOutside, kEast);
    EXPECT_TRUE(DetectRegion(blocked, { 5, 5 }).gates.empty());
}

TEST(ZooGate, APathFarAboveOrBelowTheGateIsNoWayIn)
{
    FakeEnclosureMapView raised(16, 16);
    raised.fenceRect({ 4, 4 }, { 6, 6 }).gate(kInside, kWest).path(kOutside, kFakeGroundZ + 4 * kCoordsZStep);
    EXPECT_TRUE(DetectRegion(raised, { 5, 5 }).gates.empty());

    FakeEnclosureMapView step(16, 16);
    step.fenceRect({ 4, 4 }, { 6, 6 }).gate(kInside, kWest).path(kOutside, kFakeGroundZ + 2 * kCoordsZStep);
    EXPECT_EQ(DetectRegion(step, { 5, 5 }).gates.size(), 1u);
}

TEST(ZooGate, AGateWeakerThanTheSpeciesIsAnOpening)
{
    FakeEnclosureMapView map(16, 16);
    map.fenceRect({ 4, 4 }, { 6, 6 }, 3).gate(kInside, kWest, 1).path(kOutside);
    DetectorOptions strong;
    strong.minBarrierStrength = 2;
    EXPECT_FALSE(DetectRegion(map, { 5, 5 }, strong).enclosed);
}
