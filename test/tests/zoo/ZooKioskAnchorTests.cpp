/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M23b step 17: the encounter kiosk, drawn as Paint.Wall.cpp draws a flat wall, stands on its tile edge. A hatch on
// world edge e of a tile, seen in view rotation r, is painted in screen direction (e - r) & 3; the same edge seen from
// the other side (the hatch attached to the neighbouring tile, edge e + 2) is another screen direction. So every
// rotation and both faces are checked by enumerating all 4 x 4 x 2 placements. Each is checked absolutely against the
// tile, not against another sprite: the drawn extent must match the projection of the fence's plane on that edge (the
// tile edge and the line 2 units in from it, from the ground to the top) within 1 px at its bottom row, its left and
// its right. The expected numbers come from the tile geometry alone; the paint offset and the image choice mirror
// PaintWallWall.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <openrct2/OpenRCT2.h>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/PaletteMap.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/WallObject.h>
#include <openrct2/object/WallSceneryEntry.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kKioskId = "zoo.wall.encounter_kiosk";
    constexpr int32_t kCanvas = 240;
    constexpr int32_t kOrigin = kCanvas / 2; // the tile's top corner
    constexpr int32_t kTolerancePx = 1;
    constexpr int32_t kTile = 32;
    constexpr int32_t kPlaneDepth = 2; // a fence panel fills the first 2 units in from the edge

    struct Extent
    {
        int32_t x0 = kCanvas, y0 = kCanvas, x1 = -kCanvas, y1 = -kCanvas; // origin relative, x1/y1 exclusive
        bool empty() const
        {
            return x1 < x0;
        }
    };

    // Draw an image with its origin at `at` (relative to the tile's top corner) and return what it covers.
    Extent DrawnExtent(ImageIndex image, ScreenCoordsXY at)
    {
        std::vector<Drawing::PaletteIndex> bits(kCanvas * kCanvas, Drawing::PaletteIndex::transparent);
        Drawing::RenderTarget rt = {
            .bits = bits.data(),
            .x = -kOrigin,
            .y = -kOrigin,
            .width = kCanvas,
            .height = kCanvas,
            .pitch = 0,
            .zoom_level = ZoomLevel{ 0 },
        };
        GfxDrawSpritePaletteSetSoftware(rt, ImageId(image), at, Drawing::PaletteMap::GetDefault());
        Extent e;
        for (int32_t y = 0; y < kCanvas; y++)
            for (int32_t x = 0; x < kCanvas; x++)
                if (bits[y * kCanvas + x] != Drawing::PaletteIndex::transparent)
                {
                    e.x0 = std::min(e.x0, x - kOrigin);
                    e.y0 = std::min(e.y0, y - kOrigin);
                    e.x1 = std::max(e.x1, x - kOrigin + 1);
                    e.y1 = std::max(e.y1, y - kOrigin + 1);
                }
        return e;
    }

    // World (tile-local units) to screen px from the tile's top corner, view rotation 0 (paint code is written in
    // screen-relative directions, so this holds in every rotation).
    ScreenCoordsXY Project(int32_t x, int32_t y)
    {
        return { y - x, (x + y) / 2 };
    }

    // PaintWallWall for a flat wall in screen direction d: the image it draws and the world offset it draws it at.
    struct Painted
    {
        uint32_t imageOffset;
        int32_t x, y;
    };
    Painted PaintedFor(uint8_t d, bool doubleSided)
    {
        constexpr std::array<Painted, 4> kFlat = { { { 1, 0, 0 }, { 0, 1, 31 }, { 1, 31, 0 }, { 0, 2, 1 } } };
        auto painted = kFlat[d];
        if (doubleSided && (d == 1 || d == 2))
            painted.imageOffset += 6;
        return painted;
    }

    // The fence plane on the edge of screen direction d, as a box of tile-local units: (x0, x1, y0, y1).
    std::array<int32_t, 4> PlaneFootprint(uint8_t d)
    {
        switch (d)
        {
            case 0:
                return { 0, kPlaneDepth, 0, kTile };
            case 1:
                return { 0, kTile, kTile - kPlaneDepth, kTile };
            case 2:
                return { kTile - kPlaneDepth, kTile, 0, kTile };
            default:
                return { 0, kTile, 0, kPlaneDepth };
        }
    }

    // Every way a drawn extent misses the plane's projection on the edge of screen direction d; empty when anchored.
    std::vector<std::string> AnchorViolations(const Extent& e, uint8_t d)
    {
        if (e.empty())
            return { "nothing drawn" };
        const auto [x0, x1, y0, y1] = PlaneFootprint(d);
        int32_t left = kCanvas, right = -kCanvas, bottom = -kCanvas;
        for (const auto x : { x0, x1 })
            for (const auto y : { y0, y1 })
            {
                const auto s = Project(x, y);
                left = std::min(left, s.x);
                right = std::max(right, s.x);
                bottom = std::max(bottom, s.y);
            }
        std::vector<std::string> out;
        const auto check = [&](const char* what, int32_t got, int32_t want) {
            if (std::abs(got - want) > kTolerancePx)
                out.push_back(std::string(what) + " " + std::to_string(got) + " != " + std::to_string(want));
        };
        check("bottom row", e.y1, bottom);
        check("left", e.x0, left);
        check("right", e.x1, right);
        return out;
    }

    class ScopedGraphics
    {
    public:
        ScopedGraphics()
            : _previous(gOpenRCT2NoGraphics)
        {
            gOpenRCT2NoGraphics = false; // image allocation is skipped in no-graphics mode
        }
        ~ScopedGraphics()
        {
            gOpenRCT2NoGraphics = _previous;
        }

    private:
        bool _previous;
    };

    struct LoadedWall
    {
        std::unique_ptr<Object> object;
        const WallSceneryEntry* entry{};
    };
    LoadedWall LoadWall(std::string_view id)
    {
        LoadedWall wall{ ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), true), nullptr };
        if (wall.object != nullptr)
        {
            wall.object->Load();
            wall.entry = static_cast<const WallSceneryEntry*>(wall.object->GetLegacyData());
        }
        return wall;
    }
} // namespace

class ZooKioskAnchor : public ZooTestFixture
{
};

TEST_F(ZooKioskAnchor, EveryRotationAndFaceStandsOnTheTileEdge)
{
    ScopedGraphics graphics;
    auto wall = LoadWall(kKioskId);
    ASSERT_NE(wall.entry, nullptr);
    const bool doubleSided = wall.entry->flags.has(WallSceneryFlag::isDoubleSided);
    std::array<bool, 4> seen{};
    for (uint8_t edge = 0; edge < 4; edge++)
        for (uint8_t rotation = 0; rotation < 4; rotation++)
            for (const bool neighbour : { false, true })
            {
                // the same hatch, attached to the pen tile (edge e) or to the path tile across it (edge e + 2)
                const uint8_t ownEdge = neighbour ? (edge + 2) & 3 : edge;
                const uint8_t d = (ownEdge - rotation) & 3;
                seen[d] = true;
                SCOPED_TRACE(
                    "edge " + std::to_string(edge) + ", rotation " + std::to_string(rotation) + ", "
                    + (neighbour ? "path-side tile" : "pen-side tile") + ", screen direction " + std::to_string(d));
                const auto painted = PaintedFor(d, doubleSided);
                const auto at = Project(painted.x, painted.y);
                const auto violations = AnchorViolations(DrawnExtent(wall.entry->image + painted.imageOffset, at), d);
                EXPECT_TRUE(violations.empty()) << violations.front();
            }
    EXPECT_TRUE(std::all_of(seen.begin(), seen.end(), [](bool b) { return b; }));
    wall.object->Unload();
}

// The check itself: the kiosk drawn 3 px off its paint origin, along either axis and either way, fails it in every
// direction; and the steel fence, which the game has always drawn on the edge, passes the same rule. (The art sits up to
// 1 px off the geometric plane in directions 1 and 2, as the steel fence does, so a 2 px shift towards that side lands
// back inside the 1 px tolerance; 3 px never does.)
TEST_F(ZooKioskAnchor, AnOffsetImageFailsAndTheFencePasses)
{
    ScopedGraphics graphics;
    auto kiosk = LoadWall(kKioskId);
    auto fence = LoadWall("zoo.wall.fence_steel");
    ASSERT_NE(kiosk.entry, nullptr);
    ASSERT_NE(fence.entry, nullptr);
    for (uint8_t d = 0; d < 4; d++)
    {
        SCOPED_TRACE("screen direction " + std::to_string(d));
        const auto painted = PaintedFor(d, false);
        const auto at = Project(painted.x, painted.y);
        const auto image = kiosk.entry->image + painted.imageOffset;
        EXPECT_TRUE(AnchorViolations(DrawnExtent(fence.entry->image + painted.imageOffset, at), d).empty());
        EXPECT_TRUE(AnchorViolations(DrawnExtent(image, at), d).empty());
        constexpr int32_t kShift = 3;
        for (const auto shift : { ScreenCoordsXY{ kShift, 0 }, ScreenCoordsXY{ -kShift, 0 }, ScreenCoordsXY{ 0, kShift },
                                  ScreenCoordsXY{ 0, -kShift } })
            EXPECT_FALSE(AnchorViolations(DrawnExtent(image, at + shift), d).empty()) << shift.x << "," << shift.y;
    }
    kiosk.object->Unload();
    fence.object->Unload();
}
