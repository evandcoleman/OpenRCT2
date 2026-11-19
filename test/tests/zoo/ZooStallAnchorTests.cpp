/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M20 step 6: each stall, drawn as Shop.cpp / Facility.cpp draw it, stands on its own tile. The paint code places the
// image at offset (0, 0, height) from the tile's top corner in every view rotation (Paint.TileElement.cpp moves
// SpritePosition to that corner), so the image is drawn here at that corner and checked against the tile, absolutely:
//   - every opaque pixel lies within the tile diamond's 64 px width, and nothing hangs below its bottom vertex;
//   - the lowest opaque row and the left and right columns are where the model's ground contacts project
//     (tools/zoo-art exports them from the model vertices, not from the sprite), within 1 px;
//   - a facility's door overlay (Facility.cpp: base + 4 for direction 2, + 5 for direction 1) is checked the same way.
// Nothing compares one sprite with another.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <array>
#include <optional>
#include <cmath>
#include <openrct2/OpenRCT2.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/G1Element.h>
#include <openrct2/drawing/PaletteMap.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/RideObject.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kCanvas = 200;
    constexpr int32_t kOrigin = kCanvas / 2; // the tile's top corner
    constexpr double kTolerancePx = 1.0;
    constexpr int32_t kTileHalfWidth = 32;   // the diamond's left and right vertices, at y 16
    constexpr int32_t kTileBottom = 32;      // its bottom vertex

    struct Stall
    {
        std::string_view id;
        bool facility;
    };
    constexpr std::array<Stall, 6> kStalls = { { { "zoo.ride.food_stall", false },
                                                 { "zoo.ride.drink_stall", false },
                                                 { "zoo.ride.toilets", true },
                                                 { "zoo.ride.info_kiosk", false },
                                                 { "zoo.ride.first_aid", true },
                                                 { "zoo.ride.gift_shop", false } } };

    std::string SignTruthPath(std::string_view id)
    {
        return std::string(ZOO_TEST_DATA_DIR) + "/sign-truth/" + std::string(id) + ".json";
    }

    struct Extent
    {
        int32_t x0 = kCanvas, y0 = kCanvas, x1 = -kCanvas, y1 = -kCanvas; // origin relative, x1/y1 exclusive
        bool empty() const
        {
            return x1 < x0;
        }
    };

    struct Canvas
    {
        std::array<std::array<Drawing::PaletteIndex, kCanvas>, kCanvas> bits{};

        Extent extent() const
        {
            Extent e;
            for (int32_t y = 0; y < kCanvas; y++)
                for (int32_t x = 0; x < kCanvas; x++)
                    if (bits[y][x] != Drawing::PaletteIndex::transparent)
                    {
                        e.x0 = std::min(e.x0, x - kOrigin);
                        e.y0 = std::min(e.y0, y - kOrigin);
                        e.x1 = std::max(e.x1, x - kOrigin + 1);
                        e.y1 = std::max(e.y1, y - kOrigin + 1);
                    }
            return e;
        }
    };

    // Draw an image with its corner `shift` px off the tile corner (0 in real use; the self-test shifts it).
    Canvas DrawAtTileCorner(ImageIndex image, ScreenCoordsXY shift = {})
    {
        Canvas canvas;
        Drawing::RenderTarget rt = {
            .bits = &canvas.bits[0][0],
            .x = -kOrigin,
            .y = -kOrigin,
            .width = kCanvas,
            .height = kCanvas,
            .pitch = 0,
            .zoom_level = ZoomLevel{ 0 },
        };
        GfxDrawSpritePaletteSetSoftware(rt, ImageId(image), shift, Drawing::PaletteMap::GetDefault());
        return canvas;
    }

    // Every way the drawn extent misses the tile or the projected ground contacts; empty when anchored.
    std::vector<std::string> AnchorViolations(const Extent& e, const json_t& ground)
    {
        std::vector<std::string> out;
        if (e.empty())
            return { "nothing drawn" };
        if (e.x0 < -kTileHalfWidth || e.x1 > kTileHalfWidth)
            out.push_back("wider than the tile: x " + std::to_string(e.x0) + ".." + std::to_string(e.x1));
        if (e.y1 > kTileBottom)
            out.push_back("hangs below the tile: bottom " + std::to_string(e.y1));
        const auto near = [](double got, double want) { return std::abs(got - want) <= kTolerancePx; };
        if (!near(e.y1, ground.at("bottom").get<double>()))
            out.push_back("bottom row " + std::to_string(e.y1) + " != ground " + std::to_string(ground.at("bottom").get<double>()));
        if (!near(e.x0, ground.at("left").get<double>()))
            out.push_back("left " + std::to_string(e.x0) + " != ground " + std::to_string(ground.at("left").get<double>()));
        if (!near(e.x1, ground.at("right").get<double>()))
            out.push_back("right " + std::to_string(e.x1) + " != ground " + std::to_string(ground.at("right").get<double>()));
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

    // The image the paint code draws for view direction d (Shop.cpp, Facility.cpp), and the overlay if any.
    struct PaintedImages
    {
        ImageIndex body;
        std::optional<ImageIndex> door;
    };
    PaintedImages ImagesFor(ImageIndex base, bool facility, uint8_t d)
    {
        if (!facility)
            return { base + d, std::nullopt };
        const ImageIndex body = base + ((d + 2) & 3);
        if (d == 1)
            return { body, body + 2 };
        if (d == 2)
            return { body, body + 4 };
        return { body, std::nullopt };
    }
} // namespace

class ZooStallAnchor : public ZooTestFixture
{
};

TEST_F(ZooStallAnchor, EveryViewStandsOnItsTile)
{
    for (const auto& stall : kStalls)
    {
        SCOPED_TRACE(std::string(stall.id));
        const auto truth = Json::ReadFromFile(SignTruthPath(stall.id));
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(stall.id), true);
        ASSERT_NE(object, nullptr);
        ScopedGraphics graphics;
        object->Load();
        auto& ride = static_cast<RideObject&>(*object);
        const auto base = ride.GetEntry().Cars[0].baseImageId;
        // The car images start after the three preview slots (RideObject.cpp): slot = image - first image.
        const auto first = ride.GetEntry().images_offset;
        for (uint8_t d = 0; d < 4; d++)
        {
            const auto painted = ImagesFor(base, stall.facility, d);
            for (const auto image : { std::optional<ImageIndex>(painted.body), painted.door })
            {
                if (!image)
                    continue;
                const auto slot = std::to_string(*image - first);
                SCOPED_TRACE("direction " + std::to_string(d) + ", slot " + slot);
                ASSERT_TRUE(truth.at("slots").contains(slot));
                const auto violations = AnchorViolations(DrawAtTileCorner(*image).extent(), truth["slots"][slot]["ground"]);
                EXPECT_TRUE(violations.empty()) << violations.front();
            }
        }
        object->Unload();
    }
}

// The check itself: the same image drawn 2 px off the tile corner fails it.
TEST_F(ZooStallAnchor, AnImageTwoPixelsOffItsCornerFails)
{
    const auto truth = Json::ReadFromFile(SignTruthPath("zoo.ride.food_stall"));
    auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath("zoo.ride.food_stall"), true);
    ASSERT_NE(object, nullptr);
    ScopedGraphics graphics;
    object->Load();
    auto& ride = static_cast<RideObject&>(*object);
    const auto base = ride.GetEntry().Cars[0].baseImageId;
    const auto slot = std::to_string(base - ride.GetEntry().images_offset);
    const auto& ground = truth.at("slots").at(slot).at("ground");
    EXPECT_TRUE(AnchorViolations(DrawAtTileCorner(base).extent(), ground).empty());
    EXPECT_FALSE(AnchorViolations(DrawAtTileCorner(base, { 2, 0 }).extent(), ground).empty());
    EXPECT_FALSE(AnchorViolations(DrawAtTileCorner(base, { 0, 2 }).extent(), ground).empty());
    object->Unload();
}
