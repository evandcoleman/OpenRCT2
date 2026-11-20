/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24c step 21 (D-3420, D-3449): the aquarium house, built on its 3 x 3 track piece with a footpath ringing it and a
// peep standing on every ring tile, is painted through the engine's own painters, one 32 px screen column at a time and
// arranged as the viewport arranges it, in all four rotations. Checked against the map, never against the art:
//   - every one of the nine building tiles draws one slice of the house, and the slice's lowest row lies on that
//     tile's bottom vertex (within 1 px) and its pixels stay within the tile's left and right vertices;
//   - wherever a peep and a slice share a column, the peep is drawn after the slice of a tile behind its own and
//     before the slice of a tile in front of it (red against one bound box over the whole footprint).
// The peeps are zookeepers: guest sprites live in RCT2's g1, which the test data does not have, while the zookeeper's
// are zoo art; staff and guests share the peep offset and bound box (Paint.Staff.cpp, Paint.Guest.cpp).
// The image rectangles come from the loaded object (graphics on), the tile vertices from Translate3DTo2DWithZ.

#include "ZooAquariumFixture.h"

#include <algorithm>
#include <cstdlib>
#include <array>
#include <limits>
#include <map>
#include <memory>
#include <openrct2/OpenRCT2.h>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/G1Element.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/paint/Paint.h>
#include <optional>
#include <set>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint8_t kRotations = 4;
    constexpr int32_t kColumn = 32;
    constexpr int32_t kRowTolerance = 1;    // the projection halves x + y: a vertex can land half a pixel off
    constexpr int32_t kSliceImages = 4 * 9; // 4 views of 9 tile slices (zoo_common.building_slots)
    constexpr int32_t kPeepHeight = 32;    // a standing peep's sprite reaches about this far above its feet

    struct Diamond
    {
        int32_t left, right, bottom; // screen x of the left and right vertices, screen y of the bottom vertex
    };

    // The tile's diamond on screen at height z in `rotation`.
    Diamond TileDiamond(const TileCoordsXY& tile, int32_t z, uint8_t rotation)
    {
        Diamond d{ std::numeric_limits<int32_t>::max(), std::numeric_limits<int32_t>::min(),
                   std::numeric_limits<int32_t>::min() };
        const auto origin = tile.toCoordsXY();
        for (const auto corner : { CoordsXY{ 0, 0 }, CoordsXY{ 32, 0 }, CoordsXY{ 0, 32 }, CoordsXY{ 32, 32 } })
        {
            const auto s = Translate3DTo2DWithZ(rotation, { origin + corner, z });
            d.left = std::min(d.left, s.x);
            d.right = std::max(d.right, s.x);
            d.bottom = std::max(d.bottom, s.y);
        }
        return d;
    }

    // A tile's position along the view's two depth axes, from its centre's screen position: sx = vy - vx and
    // sy = (vx + vy) / 2 for a point on the ground.
    struct ViewDepth
    {
        int32_t x, y;
    };
    ViewDepth DepthOf(const TileCoordsXY& tile, uint8_t rotation)
    {
        const auto s = Translate3DTo2DWithZ(rotation, { tile.toCoordsXY() + CoordsXY{ 16, 16 }, 0 });
        return { s.y - s.x / 2, s.y + s.x / 2 };
    }

    // Whether tile a lies wholly behind tile b in the view (and not also beside it).
    bool Behind(const TileCoordsXY& a, const TileCoordsXY& b, uint8_t rotation)
    {
        const auto da = DepthOf(a, rotation);
        const auto db = DepthOf(b, rotation);
        const bool aBehind = da.x + 32 <= db.x || da.y + 32 <= db.y;
        const bool bBehind = db.x + 32 <= da.x || db.y + 32 <= da.y;
        return aBehind && !bBehind;
    }

    std::unique_ptr<PaintSession> ColumnSession(int32_t x, int32_t y, int32_t height, uint8_t rotation)
    {
        auto session = std::make_unique<PaintSession>();
        session->rt.x = x;
        session->rt.y = y;
        session->rt.width = kColumn;
        session->rt.height = height;
        session->rt.zoom_level = ZoomLevel{ 0 };
        session->rt.cullingX = x;
        session->rt.cullingY = y;
        session->rt.cullingWidth = kColumn;
        session->rt.cullingHeight = height;
        session->CurrentRotation = rotation;
        session->QuadrantBackIndex = std::numeric_limits<uint32_t>::max();
        session->QuadrantFrontIndex = 0;
        std::fill(std::begin(session->Quadrants), std::end(session->Quadrants), nullptr);
        return session;
    }

    struct SliceDraw
    {
        TileCoordsXY tile;
        ImageIndex image;
        int32_t left, top, right, bottom; // drawn rectangle, right and bottom exclusive
        size_t order;
    };

    struct PeepDraw
    {
        TileCoordsXY tile;
        ScreenCoordsXY feet;
        size_t order;
    };
} // namespace

class ZooAquariumAnchor : public ZooAquariumFixture
{
protected:
    // Graphics on, so the house's images have their real rectangles (as the vehicle anchor fixture does).
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kAquariumObjectId) == nullptr)
            GTEST_SKIP() << "the zoo objects are not installed (ninja -C build install)";
        gOpenRCT2NoGraphics = false;
        context->GetObjectManager().UnloadAll();
        seed();
    }
    void TearDown() override
    {
        gOpenRCT2NoGraphics = true;
        ZooTestFixture::TearDown();
    }

    // The building's tiles, (7..9, 12..14).
    static std::vector<TileCoordsXY> BuildingTiles()
    {
        std::vector<TileCoordsXY> tiles;
        for (int32_t x = kCentre.x - 1; x <= kCentre.x + 1; x++)
            for (int32_t y = kCentre.y - 1; y <= kCentre.y + 1; y++)
                tiles.push_back({ x, y });
        return tiles;
    }

    // The ring of path tiles around the building, less the entrance and exit tiles on its north side.
    static std::vector<TileCoordsXY> RingTiles()
    {
        std::vector<TileCoordsXY> tiles;
        for (int32_t x = kCentre.x - 2; x <= kCentre.x + 2; x++)
            for (int32_t y = kCentre.y - 2; y <= kCentre.y + 2; y++)
            {
                const TileCoordsXY tile{ x, y };
                const bool ring = std::abs(x - kCentre.x) == 2 || std::abs(y - kCentre.y) == 2;
                if (ring && tile != kEntrance && tile != kExit)
                    tiles.push_back(tile);
            }
        return tiles;
    }

    void buildWithRing()
    {
        build();
        ASSERT_FALSE(HasFatalFailure());
        Zoo::ScriptedParkBuilder builder(gameState(), *context, Zoo::ScriptedParkBuilder::Mode::attach);
        builder.pathLine({ kCentre.x - 2, kCentre.y - 2 }, { kCentre.x - 2, kCentre.y + 2 })
            .pathLine({ kCentre.x + 2, kCentre.y - 2 }, { kCentre.x + 2, kCentre.y + 2 })
            .pathLine({ kCentre.x - 2, kCentre.y + 2 }, { kCentre.x + 2, kCentre.y + 2 })
            .pathLine({ kCentre.x, kCentre.y - 2 }, { kCentre.x, kCentre.y - 2 });
        const auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        for (const auto& tile : RingTiles())
        {
            GameActions::StaffHireNewAction action(false, StaffType::zookeeper, kObjectEntryIndexNull, 0);
            const auto hired = run(action);
            ASSERT_EQ(hired.error, GameActions::Status::ok);
            auto* keeper = gameState().entities.tryGetEntity<Staff>(
                hired.getData<GameActions::StaffHireNewActionResult>().StaffEntityId);
            ASSERT_NE(keeper, nullptr);
            ASSERT_EQ(keeper->place(TileCoordsXYZ(CoordsXYZ{ tile.toCoordsXY(), kGroundZ }), true).error, GameActions::Status::ok);
            // standing on the path, as it would be a tick later, not dropping onto it
            keeper->moveTo({ tile.toCoordsXY() + CoordsXY{ 16, 16 }, kGroundZ });
            keeper->setState(PeepState::patrolling);
            keeper->updateCurrentAnimationType();
            ASSERT_GT(keeper->spriteData.width, 0) << "the zookeeper's animations are not loaded";
        }
        gameState().entities.updateEntitiesSpatialIndex(); // as the game loop does after each tick
    }

    // Paints every column over the building and its ring in `rotation`; returns the slices and peeps drawn, each
    // column's draw order restarting from 0 (so orders compare only within one column, as the viewport draws them).
    void paintColumns(
        uint8_t rotation, ImageIndex firstSlice, std::vector<std::vector<SliceDraw>>& slices,
        std::vector<std::vector<PeepDraw>>& peeps)
    {
        int32_t left = std::numeric_limits<int32_t>::max();
        int32_t right = std::numeric_limits<int32_t>::min();
        int32_t top = std::numeric_limits<int32_t>::max();
        int32_t bottom = std::numeric_limits<int32_t>::min();
        for (const auto& tile : RingTiles())
        {
            const auto d = TileDiamond(tile, kGroundZ, rotation);
            left = std::min(left, d.left);
            right = std::max(right, d.right);
            bottom = std::max(bottom, d.bottom);
            top = std::min(top, d.bottom - 32 - 128);
        }
        for (int32_t x = (left / kColumn - 1) * kColumn; x < right + kColumn; x += kColumn)
        {
            auto session = ColumnSession(x, top, bottom - top, rotation);
            PaintSessionGenerate(*session);
            PaintSessionArrange(*session);
            std::vector<SliceDraw> columnSlices;
            std::vector<PeepDraw> columnPeeps;
            size_t order = 0;
            for (const PaintStruct* ps = session->PaintHead; ps != nullptr; ps = ps->NextQuadrantEntry, order++)
            {
                const auto image = ps->image_id.GetIndex();
                if (ps->Entity != nullptr && ps->Entity->is<Staff>())
                {
                    const TileCoordsXY tile{ CoordsXY{ ps->Entity->x, ps->Entity->y } };
                    columnPeeps.push_back({ tile, ps->ScreenPos, order });
                }
                else if (image >= firstSlice && image < firstSlice + kSliceImages)
                {
                    const auto* g1 = GfxGetG1Element(image);
                    if (g1 == nullptr)
                        continue;
                    const auto l = ps->ScreenPos.x + g1->xOffset;
                    const auto t = ps->ScreenPos.y + g1->yOffset;
                    columnSlices.push_back({ TileCoordsXY{ ps->MapPos }, image, l, t, l + g1->width, t + g1->height, order });
                }
            }
            slices.push_back(std::move(columnSlices));
            peeps.push_back(std::move(columnPeeps));
        }
    }
};

TEST_F(ZooAquariumAnchor, EverySliceStandsOnItsTileAndPeepsSortAroundIt)
{
    buildWithRing();
    ASSERT_FALSE(HasFatalFailure());
    const auto* rideEntry = GetRide(ride)->getRideEntry();
    ASSERT_NE(rideEntry, nullptr);
    const auto firstSlice = rideEntry->Cars[0].baseImageId;
    const auto buildingTiles = BuildingTiles();

    size_t comparedInFront = 0;
    size_t comparedBehind = 0;
    for (uint8_t rotation = 0; rotation < kRotations; rotation++)
    {
        SCOPED_TRACE("rotation " + std::to_string(rotation));
        std::vector<std::vector<SliceDraw>> slices;
        std::vector<std::vector<PeepDraw>> peeps;
        paintColumns(rotation, firstSlice, slices, peeps);

        // (a) one slice per building tile, standing on it
        std::map<std::pair<int32_t, int32_t>, std::set<ImageIndex>> imagesByTile;
        for (const auto& column : slices)
        {
            for (const auto& s : column)
            {
                imagesByTile[{ s.tile.x, s.tile.y }].insert(s.image);
                const auto d = TileDiamond(s.tile, kGroundZ, rotation);
                const auto where = "tile " + std::to_string(s.tile.x) + "," + std::to_string(s.tile.y) + ", image "
                    + std::to_string(s.image - firstSlice);
                EXPECT_LE(std::abs(s.bottom - d.bottom), kRowTolerance)
                    << where << ": bottom row " << s.bottom << ", the tile's bottom vertex " << d.bottom;
                EXPECT_GE(s.left, d.left) << where << ": drawn from x " << s.left << ", the tile's left vertex " << d.left;
                EXPECT_LE(s.right, d.right) << where << ": drawn to x " << s.right << ", the tile's right vertex " << d.right;
            }
        }
        for (const auto& tile : buildingTiles)
        {
            const auto it = imagesByTile.find({ tile.x, tile.y });
            EXPECT_TRUE(it != imagesByTile.end() && it->second.size() == 1)
                << "tile " << tile.x << "," << tile.y << " draws " << (it == imagesByTile.end() ? 0 : it->second.size())
                << " slice images";
        }

        // (b) peeps on the ring sort against the slices they share a column with
        for (size_t c = 0; c < slices.size(); c++)
        {
            for (const auto& g : peeps[c])
            {
                for (const auto& s : slices[c])
                {
                    const bool sharesX = g.feet.x >= s.left && g.feet.x < s.right;
                    const bool sharesY = g.feet.y > s.top && g.feet.y - kPeepHeight < s.bottom;
                    if (!sharesX || !sharesY)
                        continue;
                    const auto pair = "peep on " + std::to_string(g.tile.x) + "," + std::to_string(g.tile.y)
                        + ", slice of " + std::to_string(s.tile.x) + "," + std::to_string(s.tile.y);
                    if (Behind(s.tile, g.tile, rotation))
                    {
                        comparedInFront++;
                        EXPECT_GT(g.order, s.order) << pair << ": the peep in front is drawn under the house";
                    }
                    else if (Behind(g.tile, s.tile, rotation))
                    {
                        comparedBehind++;
                        EXPECT_LT(g.order, s.order) << pair << ": the peep behind is drawn over the house";
                    }
                }
            }
        }
    }
    EXPECT_GT(comparedInFront, 0u) << "no peep in front of the house shared a column with it";
    EXPECT_GT(comparedBehind, 0u) << "no peep behind the house shared a column with it";
}
