/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// PLAN 5.4 #2: the packaged object, as the engine reads it (quantised images + x/y offsets),
// drawn at an entity's screen anchor must match ground truth from the model geometry
// (tools/zoo-art/export_sprite_truth.py), within 1 px. Absolute: nothing here compares a
// sprite with another sprite.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <array>
#include <cmath>
#include <optional>
#include <openrct2/OpenRCT2.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/PaletteMap.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/zoo/object/AnimalObject.h>

#include <string>
#include <string_view>
#include <utility>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kCanvas = 200; // same window as inferMaxAnimationDimensions
    constexpr int32_t kAnchor = kCanvas / 2;
    constexpr double kTolerancePx = 1.0;
    // A juvenile is never a speck: its height, measured as D-1601 measures every species (the tallest view of the idle
    // frames), is at least this (D-1907).
    constexpr double kJuvenileMinHeightPx = 5.0;
    constexpr std::string_view kJuvenilePrefix = "juvenile_";

    struct TruthAnimation
    {
        AnimalAnimation animation;
        LifeStage stage;
    };

    // "walk" is the adult walk, "juvenile_walk" the juvenile one (tools/zoo-art/render_sprites.py).
    std::optional<TruthAnimation> ParseTruthAnimation(std::string_view name)
    {
        auto stage = LifeStage::adult;
        if (name.starts_with(kJuvenilePrefix))
        {
            stage = LifeStage::juvenile;
            name.remove_prefix(kJuvenilePrefix.size());
        }
        constexpr std::array<std::pair<std::string_view, AnimalAnimation>, 3> kNames = {
            { { "walk", AnimalAnimation::walk }, { "idle", AnimalAnimation::idle }, { "eat", AnimalAnimation::eat } }
        };
        for (const auto& [text, animation] : kNames)
        {
            if (name == text)
                return TruthAnimation{ animation, stage };
        }
        return std::nullopt;
    }

    struct Canvas
    {
        std::array<std::array<Drawing::PaletteIndex, kCanvas>, kCanvas> bits{};

        bool opaque(int32_t relX, int32_t relY) const
        {
            const auto x = relX + kAnchor;
            const auto y = relY + kAnchor;
            if (x < 0 || y < 0 || x >= kCanvas || y >= kCanvas)
                return false;
            return bits[y][x] != Drawing::PaletteIndex::transparent;
        }
    };

    // Draws `image` the way entity painting does: image offset applied at the anchor.
    Canvas DrawAtAnchor(ImageIndex image)
    {
        Canvas canvas;
        Drawing::RenderTarget rt = {
            .bits = &canvas.bits[0][0],
            .x = -kAnchor,
            .y = -kAnchor,
            .width = kCanvas,
            .height = kCanvas,
            .pitch = 0,
            .zoom_level = ZoomLevel{ 0 },
        };
        // Identity palette: remap palettes come from g1, which a headless test does not load,
        // and this test checks geometry, not colour.
        GfxDrawSpritePaletteSetSoftware(rt, ImageId(image), { 0, 0 }, Drawing::PaletteMap::GetDefault());
        return canvas;
    }

    struct Extent
    {
        int32_t x0 = kCanvas, y0 = kCanvas, x1 = -kCanvas, y1 = -kCanvas; // anchor relative, x1/y1 exclusive
        bool empty() const
        {
            return x1 < x0;
        }
    };

    Extent OpaqueExtent(const Canvas& canvas)
    {
        Extent e;
        for (int32_t y = -kAnchor; y < kAnchor; y++)
        {
            for (int32_t x = -kAnchor; x < kAnchor; x++)
            {
                if (!canvas.opaque(x, y))
                    continue;
                e.x0 = std::min(e.x0, x);
                e.y0 = std::min(e.y0, y);
                e.x1 = std::max(e.x1, x + 1);
                e.y1 = std::max(e.y1, y + 1);
            }
        }
        return e;
    }

    // An opaque pixel at (or within 1 px of, 2 px above) the projected contact point.
    bool HitsContact(const Canvas& canvas, double cx, double cy)
    {
        const auto px = static_cast<int32_t>(std::floor(cx));
        const auto py = static_cast<int32_t>(std::floor(cy));
        for (int32_t dy = -2; dy <= 1; dy++)
            for (int32_t dx = -1; dx <= 1; dx++)
                if (canvas.opaque(px + dx, py + dy))
                    return true;
        return false;
    }

    class ScopedGraphics
    {
    public:
        ScopedGraphics()
            : _previous(gOpenRCT2NoGraphics)
        {
            // Image allocation is skipped in no-graphics mode; the software draw needs it.
            gOpenRCT2NoGraphics = false;
        }
        ~ScopedGraphics()
        {
            gOpenRCT2NoGraphics = _previous;
        }

    private:
        bool _previous;
    };
} // namespace

// Every species (M5): each one's truth file comes from its own model (tools/zoo-art/make_all.sh).
class ZooSpriteAnchor
    : public ZooTestFixture
    , public testing::WithParamInterface<std::string_view>
{
};

TEST_P(ZooSpriteAnchor, FeetMatchGeometryAtEntityPosition)
{
    const auto truth = Json::ReadFromFile(SpriteTruthPath(GetParam()));
    ASSERT_TRUE(truth.contains("images"));
    const auto& images = truth.at("images");

    auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(GetParam()), true);
    ASSERT_NE(object, nullptr);
    auto& animal = static_cast<AnimalObject&>(*object);
    ASSERT_EQ(images.size(), animal.getRequiredImageCount());

    ScopedGraphics graphics;
    animal.Load();
    struct UnloadOnExit
    {
        AnimalObject& object;
        ~UnloadOnExit()
        {
            object.Unload();
        }
    } unloadOnExit{ animal };
    // Walk frame 0, view 0 is the object's first image.
    const auto firstImage = animal.getImage(AnimalAnimation::walk, 0, 0);
    ASSERT_NE(firstImage, kImageIndexUndefined);
    ASSERT_EQ(animal.getRelativeImage(AnimalAnimation::walk, 0, 0), 0u);

    double juvenileIdleHeight = 0;
    size_t adultImages = 0;
    size_t juvenileImages = 0;
    for (size_t i = 0; i < images.size(); i++)
    {
        const auto& expected = images[i];
        SCOPED_TRACE(
            "image " + std::to_string(i) + " " + expected["anim"].get<std::string>() + " frame "
            + std::to_string(expected["frame"].get<int>()) + " dir " + std::to_string(expected["dir"].get<int>()));

        // The engine finds this image where the truth lists it: same animation, stage, frame and view.
        const auto parsed = ParseTruthAnimation(expected["anim"].get<std::string>());
        ASSERT_TRUE(parsed.has_value());
        const auto frame = static_cast<uint8_t>(expected["frame"].get<int>());
        const auto view = static_cast<uint8_t>(expected["dir"].get<int>());
        EXPECT_EQ(animal.getRelativeImage(parsed->animation, frame, view, parsed->stage), i);
        const auto height = expected["bbox"][3].get<double>() - expected["bbox"][1].get<double>();
        if (parsed->stage == LifeStage::juvenile)
        {
            juvenileImages++;
            if (parsed->animation == AnimalAnimation::idle)
                juvenileIdleHeight = std::max(juvenileIdleHeight, height);
        }
        else
        {
            adultImages++;
        }

        const auto canvas = DrawAtAnchor(firstImage + static_cast<ImageIndex>(i));
        const auto extent = OpaqueExtent(canvas);
        ASSERT_FALSE(extent.empty());

        const auto& bbox = expected["bbox"];
        EXPECT_NEAR(extent.x0, bbox[0].get<double>(), kTolerancePx);
        EXPECT_NEAR(extent.y0, bbox[1].get<double>(), kTolerancePx);
        EXPECT_NEAR(extent.x1, bbox[2].get<double>(), kTolerancePx);
        // Feet row: the lowest opaque row sits where the geometry's lowest point projects.
        EXPECT_NEAR(extent.y1, bbox[3].get<double>(), kTolerancePx);

        // A 1x1 footprint centred on the entity projects to a diamond with corners at
        // (0,-16), (32,0), (0,16), (-32,0); every ground contact is inside it and drawn.
        for (const auto& contact : expected["contacts"])
        {
            const auto cx = contact[0].get<double>();
            const auto cy = contact[1].get<double>();
            EXPECT_LE(std::abs(cx) / 32.0 + std::abs(cy) / 16.0, 1.0 + 1e-6) << "contact outside the footprint";
            EXPECT_TRUE(HitsContact(canvas, cx, cy)) << "no opaque pixel at contact (" << cx << ", " << cy << ")";
        }
    }

    // Not vacuous: the juvenile set is in the truth, image for image with the adult one.
    EXPECT_TRUE(animal.hasJuvenileImages());
    EXPECT_EQ(juvenileImages, adultImages);
    EXPECT_GE(juvenileIdleHeight, kJuvenileMinHeightPx) << "the juvenile is a speck";
}

// The dung pile (D-1408) lies on the ground at the entity position: bottom row on the anchor row,
// centred, inside the footprint diamond.
TEST_P(ZooSpriteAnchor, DungPileSitsOnTheGroundAtEntityPosition)
{
    auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(GetParam()), true);
    ASSERT_NE(object, nullptr);
    auto& animal = static_cast<AnimalObject&>(*object);
    ScopedGraphics graphics;
    animal.Load();
    const auto image = animal.getDungImage();
    ASSERT_NE(image, kImageIndexUndefined);
    const auto extent = OpaqueExtent(DrawAtAnchor(image));
    animal.Unload();
    ASSERT_FALSE(extent.empty());
    EXPECT_EQ(extent.y1, 1);
    EXPECT_LE(std::abs(extent.x0 + extent.x1 - 1), 1); // centred within a pixel
    // On the anchor row the footprint diamond spans x -32..32.
    EXPECT_GE(extent.x0, -32);
    EXPECT_LE(extent.x1 - 1, 32);
    EXPECT_GE(extent.y0, -16) << "taller than a pile";
}

INSTANTIATE_TEST_SUITE_P(
    EverySpecies, ZooSpriteAnchor, testing::ValuesIn(kSpeciesObjectIds),
    [](const testing::TestParamInfo<std::string_view>& info) {
        return std::string(info.param.substr(info.param.rfind('.') + 1));
    });
