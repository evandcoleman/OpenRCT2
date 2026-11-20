/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M23b (D-3353): an animal standing near a walled edge of its tile keeps its sort box out of that wall's box, so the
// sort cannot draw the wall over it. The m23 tour found the serving zebra's head under the kiosk in two rotations: it
// stands at EdgeStandingSpot, 8 units in from the hatch's edge, and its 24-unit box reached 4 units across the edge.
// Paint.Wall.cpp puts a flat wall's box 1 unit thick at 1 unit in from the edge on its own tile (its neighbour's at 30),
// so a box that starts 3 units in from a walled edge is clear of either side's wall. The paint code rotates a sort box's
// offset into the view (CreateNormalPaintStruct), so the box stays a square centred on the animal: the same box in
// every rotation, as the footprint box and the beside-a-support box are.

#include <array>
#include <gtest/gtest.h>
#include <openrct2/world/Location.hpp>
#include <openrct2/zoo/paint/Paint.Animal.h>
#include <openrct2/zoo/welfare/Habitat.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;

namespace
{
    constexpr TileCoordsXY kTile{ 21, 21 };
    constexpr int32_t kClear = 3; // wall boxes fill tile-local units 1..2 (own side) and 30..31 (neighbour's)
    const AnimalBox kFootprintBox{ { -12, -12, 0 }, { 24, 24, 16 } }; // AnimalBoundBox for a 1x1 animal

    // The box's absolute extent on the axis of edge d, as [low, high].
    std::pair<int32_t, int32_t> Span(const AnimalBox& box, const CoordsXY& at, Direction d)
    {
        const bool alongX = d == 0 || d == 2;
        const auto origin = alongX ? at.x + box.offset.x : at.y + box.offset.y;
        return { origin, origin + (alongX ? box.length.x : box.length.y) };
    }
} // namespace

TEST(ZooAnimalWallBox, AnAnimalAtAHatchKeepsItsBoxOutOfTheWall)
{
    const auto tileStart = kTile.toCoordsXY();
    for (Direction d = 0; d < 4; d++)
    {
        SCOPED_TRACE("walled edge " + std::to_string(d));
        const auto at = EdgeStandingSpot(kTile, d);
        std::array<bool, 4> walled{};
        walled[d] = true;
        const auto box = ClearOfWalls(kFootprintBox, at, walled);
        const auto [low, high] = Span(box, at, d);
        const auto edgeLow = (d == 0 || d == 2) ? tileStart.x : tileStart.y;
        if (d == 0 || d == 3)
            EXPECT_GE(low, edgeLow + kClear);
        else
            EXPECT_LE(high, edgeLow + kCoordsXYStep - kClear);
        EXPECT_GT(high, low) << "the box keeps a body";
        // the animal's own position stays inside its box
        const auto pos = (d == 0 || d == 2) ? at.x : at.y;
        EXPECT_TRUE(pos >= low && pos <= high);
        // a square centred on the animal, so no view rotation moves it
        EXPECT_EQ(box.length.x, box.length.y);
        EXPECT_EQ(box.offset.x, -box.length.x / 2);
        EXPECT_EQ(box.offset.y, -box.length.y / 2);
        EXPECT_EQ(box.offset.z, kFootprintBox.offset.z);
        EXPECT_EQ(box.length.z, kFootprintBox.length.z);
    }
}

TEST(ZooAnimalWallBox, OpenEdgesKeepTheFootprintBox)
{
    const auto at = EdgeStandingSpot(kTile, 3);
    const auto box = ClearOfWalls(kFootprintBox, at, {});
    EXPECT_EQ(box.offset, kFootprintBox.offset);
    EXPECT_EQ(box.length, kFootprintBox.length);
    // and a walled edge the box does not reach changes nothing
    const auto centre = kTile.toCoordsXY().toTileCentre();
    const auto clear = ClearOfWalls(kFootprintBox, centre, { true, true, true, true });
    EXPECT_EQ(clear.offset, kFootprintBox.offset);
    EXPECT_EQ(clear.length, kFootprintBox.length);
}
