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

#include "ZooSpeciesRoster.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <array>
#include <cmath>
#include <filesystem>
#include <optional>
#include <openrct2/OpenRCT2.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/G1Element.h>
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
        constexpr std::array<std::pair<std::string_view, AnimalAnimation>, 5> kNames = { {
            { "walk", AnimalAnimation::walk },
            { "idle", AnimalAnimation::idle },
            { "eat", AnimalAnimation::eat },
            { "swim", AnimalAnimation::swim },
            { "fly", AnimalAnimation::fly },
        } };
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

    // Draws `image` the way entity painting does: image offset applied at the anchor. At zoom n the canvas holds
    // zoom-n pixels with the anchor still at its centre, as a zoomed-out viewport draws.
    Canvas DrawAtAnchor(ImageIndex image, ZoomLevel zoom = ZoomLevel{ 0 })
    {
        Canvas canvas;
        Drawing::RenderTarget rt = {
            .bits = &canvas.bits[0][0],
            .x = -kAnchor,
            .y = -kAnchor,
            .width = kCanvas,
            .height = kCanvas,
            .pitch = 0,
            .zoom_level = zoom,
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

    // D-3610: truth image i's index in the object's image table. It is its place in the truth list, except in a species
    // that gained an animation after its first art pass (the capybara's swim): those images follow the dung pile, and
    // every image of such a species carries its `index`.
    ImageIndex TruthIndex(const json_t& images, size_t i)
    {
        return images[i].value("index", static_cast<ImageIndex>(i));
    }

    // One past the last rendered image's table index.
    ImageIndex TruthTableEnd(const json_t& images)
    {
        ImageIndex end = 0;
        for (size_t i = 0; i < images.size(); i++)
            end = std::max(end, TruthIndex(images, i) + 1);
        return end;
    }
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
    ASSERT_EQ(TruthTableEnd(images), animal.getRequiredImageCount());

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
        EXPECT_EQ(animal.getRelativeImage(parsed->animation, frame, view, parsed->stage), TruthIndex(images, i));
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

        const auto canvas = DrawAtAnchor(firstImage + TruthIndex(images, i));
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

// Swim frames (M21b, D-3117): the engine draws a swimmer at the water surface (Animal z = water height, D-3108), so each
// swim image is the part of the animal above that plane: its geometry's lowest point is exactly z = 0 and its lowest
// opaque row is where that point projects. The species' own frames are drawn, never the walk fallback.
class ZooSwimSprite
    : public ZooTestFixture
    , public testing::WithParamInterface<std::string>
{
};

// D-3653: a swimmer whose swim slot silently holds its walk frames (D-3104) swims on walk art drawn on top of the water.
// Every swimmer in the object data, not only the ones a list remembers: eight swim frames per age, none of them a walk image.
// D-3652: a wader's swim slot holds its wade pose, shown in shallows, so the same holds for every wader.
TEST_P(ZooSwimSprite, SwimFramesAreNotTheWalkFallback)
{
    auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(GetParam()), false);
    ASSERT_NE(object, nullptr);
    const auto& animal = static_cast<const AnimalObject&>(*object);
    ASSERT_NE(animal.getSpecies().waterAccess(), WaterAccess::dry) << "a swimmer or a wader";
    const auto problems = SwimFallbackProblems(animal);
    EXPECT_TRUE(problems.empty()) << problems.front();
}

TEST_P(ZooSwimSprite, SwimFramesAreCutAtTheWaterSurface)
{
    const auto truth = Json::ReadFromFile(SpriteTruthPath(GetParam()));
    auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(GetParam()), true);
    ASSERT_NE(object, nullptr);
    auto& animal = static_cast<AnimalObject&>(*object);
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
    const auto firstImage = animal.getImage(AnimalAnimation::walk, 0, 0);

    for (const auto stage : { LifeStage::adult, LifeStage::juvenile })
    {
        EXPECT_NE(
            animal.getRelativeImage(AnimalAnimation::swim, 0, 0, stage),
            animal.getRelativeImage(AnimalAnimation::walk, 0, 0, stage))
            << "the swim frames fall back to the walk frames";
    }
    size_t swimImages = 0;
    for (size_t i = 0; i < truth.at("images").size(); i++)
    {
        const auto& expected = truth.at("images")[i];
        const auto parsed = ParseTruthAnimation(expected["anim"].get<std::string>());
        ASSERT_TRUE(parsed.has_value());
        if (parsed->animation != AnimalAnimation::swim)
        {
            EXPECT_FALSE(expected.contains("waterline")) << "image " << i << " is cut but does not swim";
            continue;
        }
        swimImages++;
        SCOPED_TRACE("swim image " + std::to_string(i));
        ASSERT_TRUE(expected.value("waterline", false));
        EXPECT_EQ(expected["zMin"].get<double>(), 0.0) << "the lowest point is not on the water surface";
        const auto extent = OpaqueExtent(DrawAtAnchor(firstImage + TruthIndex(truth.at("images"), i)));
        ASSERT_FALSE(extent.empty());
        EXPECT_NEAR(extent.y1, expected["bbox"][3].get<double>(), kTolerancePx) << "the waterline row";
        EXPECT_FALSE(expected["contacts"].empty()) << "nothing touches the surface";
    }
    EXPECT_EQ(swimImages, 2u * 8 * 4) << "adult and juvenile, eight frames, four views";
}

INSTANTIATE_TEST_SUITE_P(
    Swimmers, ZooSwimSprite, testing::ValuesIn(SwimmerIdsFromData()),
    [](const testing::TestParamInfo<std::string>& info) {
        return std::string(info.param.substr(info.param.rfind('.') + 1));
    });

// D-3652: a wader in shallows is drawn at the water surface too, with its wade pose: the same checks.
INSTANTIATE_TEST_SUITE_P(
    Waders, ZooSwimSprite, testing::ValuesIn(WaderIdsFromData()),
    [](const testing::TestParamInfo<std::string>& info) {
        return std::string(info.param.substr(info.param.rfind('.') + 1));
    });

// Fly frames (M21c): a flier is drawn at its own position in the air, with its feet (the lowest point of the model) on
// the anchor, like a walker; its own frames are drawn, never the walk fallback.
class ZooFlySprite
    : public ZooTestFixture
    , public testing::WithParamInterface<std::string_view>
{
};

TEST_P(ZooFlySprite, FlyFramesHaveTheirFeetOnTheAnchor)
{
    const auto truth = Json::ReadFromFile(SpriteTruthPath(GetParam()));
    auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(GetParam()), true);
    ASSERT_NE(object, nullptr);
    auto& animal = static_cast<AnimalObject&>(*object);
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
    const auto firstImage = animal.getImage(AnimalAnimation::walk, 0, 0);

    for (const auto stage : { LifeStage::adult, LifeStage::juvenile })
    {
        EXPECT_NE(
            animal.getRelativeImage(AnimalAnimation::fly, 0, 0, stage),
            animal.getRelativeImage(AnimalAnimation::walk, 0, 0, stage))
            << "the fly frames fall back to the walk frames";
    }
    size_t flyImages = 0;
    for (size_t i = 0; i < truth.at("images").size(); i++)
    {
        const auto& expected = truth.at("images")[i];
        const auto parsed = ParseTruthAnimation(expected["anim"].get<std::string>());
        ASSERT_TRUE(parsed.has_value());
        if (parsed->animation != AnimalAnimation::fly)
            continue;
        flyImages++;
        SCOPED_TRACE("fly image " + std::to_string(i));
        // The lowest point of the model projects at or below the anchor row (feet on it, never floating above it), and
        // the drawn sprite ends on that row.
        EXPECT_GE(expected["bbox"][3].get<double>(), 0.0) << "the model floats above its anchor";
        const auto canvas = DrawAtAnchor(firstImage + TruthIndex(truth.at("images"), i));
        const auto extent = OpaqueExtent(canvas);
        ASSERT_FALSE(extent.empty());
        EXPECT_NEAR(extent.y1, expected["bbox"][3].get<double>(), kTolerancePx) << "the feet row";
        EXPECT_FALSE(expected["contacts"].empty()) << "nothing marks the feet";
        for (const auto& contact : expected["contacts"])
            EXPECT_TRUE(HitsContact(canvas, contact[0].get<double>(), contact[1].get<double>())) << "no pixel at a foot";
    }
    EXPECT_EQ(flyImages, 2u * 8 * 4) << "adult and juvenile, eight frames, four views";
}

INSTANTIATE_TEST_SUITE_P(
    Fliers, ZooFlySprite, testing::ValuesIn(kFlierObjectIds),
    [](const testing::TestParamInfo<std::string_view>& info) {
        return std::string(info.param.substr(info.param.rfind('.') + 1));
    });

// The ground shadow (M21c) lies flat on the ground at the entity's ground position, centred on it and inside the
// footprint diamond, in an image of its own after the animation frames and the dung pile.
class ZooFlierShadowSprite
    : public ZooTestFixture
    , public testing::WithParamInterface<std::string_view>
{
};

TEST_P(ZooFlierShadowSprite, ShadowImageLoadsAndLiesFlatOnTheAnchor)
{
    auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(GetParam()), true);
    ASSERT_NE(object, nullptr);
    auto& animal = static_cast<AnimalObject&>(*object);
    ASSERT_TRUE(animal.getSpecies().shadowImage.has_value()) << "no shadowImage, or it is past the last image";
    EXPECT_GE(*animal.getSpecies().shadowImage, animal.getRequiredImageCount()) << "inside the animation frames";
    EXPECT_NE(animal.getSpecies().shadowImage, animal.getSpecies().dungImage) << "the dung pile's image";
    ScopedGraphics graphics;
    animal.Load();
    const auto image = animal.getShadowImage();
    ASSERT_NE(image, kImageIndexUndefined);
    const auto extent = OpaqueExtent(DrawAtAnchor(image));
    animal.Unload();
    ASSERT_FALSE(extent.empty());
    EXPECT_LE(std::abs(extent.x0 + extent.x1 - 1), 1) << "centred on the entity";
    EXPECT_LE(std::abs(extent.y0 + extent.y1 - 1), 2) << "centred on the entity";
    EXPECT_GE(extent.x0, -32);
    EXPECT_LE(extent.x1 - 1, 32);
    EXPECT_GE(extent.y0, -16);
    EXPECT_LE(extent.y1 - 1, 16);
}

INSTANTIATE_TEST_SUITE_P(
    Fliers, ZooFlierShadowSprite, testing::ValuesIn(kFlierObjectIds),
    [](const testing::TestParamInfo<std::string_view>& info) {
        return std::string(info.param.substr(info.param.rfind('.') + 1));
    });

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

namespace
{
    // Zoom variants (M10, D-2004): every animal image carries its own zoom-1 sprite, and that one its zoom-2 sprite.
    constexpr std::array<ZoomLevel, 2> kVariantZooms = { ZoomLevel{ 1 }, ZoomLevel{ 2 } };

    // The image the engine draws in place of `image` one zoom level down, or nothing when it downsamples `image`.
    std::optional<ImageIndex> ZoomVariant(ImageIndex image)
    {
        const auto* g1 = GfxGetG1Element(ImageId(image));
        if (g1 == nullptr || !g1->flags.has(G1Flag::hasZoomSprite))
            return std::nullopt;
        return static_cast<ImageIndex>(static_cast<int64_t>(image) - g1->zoomedOffset);
    }

    bool SamePixels(const Canvas& a, const Canvas& b)
    {
        return a.bits == b.bits;
    }

    struct LoadedAnimal
    {
        std::unique_ptr<Object> object;
        AnimalObject& animal;
        ~LoadedAnimal()
        {
            animal.Unload();
        }
    };

    std::unique_ptr<Object> LoadAnimalWithImages(std::string_view objectId)
    {
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(objectId), true);
        if (object != nullptr)
            static_cast<AnimalObject&>(*object).Load();
        return object;
    }
} // namespace

// At zoom 1 and 2 the drawn sprite sits where the model geometry projects at that zoom (truth / 2^n), within 1 px:
// feet on the anchor row, every ground contact drawn inside the footprint diamond. Drawn from the zoom variant, not
// a downsample of the zoom-0 image.
TEST_P(ZooSpriteAnchor, ZoomVariantFeetOnAnchor)
{
    const auto truth = Json::ReadFromFile(SpriteTruthPath(GetParam()));
    const auto& images = truth.at("images");
    ScopedGraphics graphics;
    auto object = LoadAnimalWithImages(GetParam());
    ASSERT_NE(object, nullptr);
    auto& animal = static_cast<AnimalObject&>(*object);
    LoadedAnimal loaded{ std::move(object), animal };
    const auto firstImage = loaded.animal.getImage(AnimalAnimation::walk, 0, 0);
    ASSERT_NE(firstImage, kImageIndexUndefined);

    for (size_t i = 0; i < images.size(); i++)
    {
        const auto& expected = images[i];
        const auto image = firstImage + TruthIndex(images, i);
        ASSERT_TRUE(ZoomVariant(image).has_value()) << "image " << i << " has no zoom-1 sprite";
        for (const auto& zoom : kVariantZooms)
        {
            SCOPED_TRACE(
                "image " + std::to_string(i) + " " + expected["anim"].get<std::string>() + " frame "
                + std::to_string(expected["frame"].get<int>()) + " dir " + std::to_string(expected["dir"].get<int>())
                + " zoom " + std::to_string(static_cast<int>(static_cast<int8_t>(zoom))));
            const double scale = 1 << static_cast<int8_t>(zoom);
            const auto canvas = DrawAtAnchor(image, zoom);
            const auto extent = OpaqueExtent(canvas);
            ASSERT_FALSE(extent.empty());
            const auto& bbox = expected["bbox"];
            EXPECT_NEAR(extent.x0, bbox[0].get<double>() / scale, kTolerancePx);
            EXPECT_NEAR(extent.y0, bbox[1].get<double>() / scale, kTolerancePx);
            EXPECT_NEAR(extent.x1, bbox[2].get<double>() / scale, kTolerancePx);
            EXPECT_NEAR(extent.y1, bbox[3].get<double>() / scale, kTolerancePx) << "feet row";
            for (const auto& contact : expected["contacts"])
            {
                const auto cx = contact[0].get<double>() / scale;
                const auto cy = contact[1].get<double>() / scale;
                EXPECT_LE(std::abs(cx) / (32.0 / scale) + std::abs(cy) / (16.0 / scale), 1.0 + 1e-6)
                    << "contact outside the footprint";
                EXPECT_TRUE(HitsContact(canvas, cx, cy)) << "no opaque pixel at contact (" << cx << ", " << cy << ")";
            }
        }
    }
}

// The offset sign: drawing image i at zoom n puts exactly the pixels of its zoom-n variant on screen, the variants
// follow the zoom-0 images in the same order (zoom-1 set, then zoom-2 set) after the dung pile and, for a flier, its
// ground shadow, and a zoom-2 sprite has no further variant.
TEST_P(ZooSpriteAnchor, ZoomVariantIsTheOneDrawn)
{
    const auto truth = Json::ReadFromFile(SpriteTruthPath(GetParam()));
    const auto& images = truth.at("images");
    const auto count = images.size();
    ScopedGraphics graphics;
    auto object = LoadAnimalWithImages(GetParam());
    ASSERT_NE(object, nullptr);
    auto& animal = static_cast<AnimalObject&>(*object);
    LoadedAnimal loaded{ std::move(object), animal };
    const auto firstImage = loaded.animal.getImage(AnimalAnimation::walk, 0, 0);
    const auto dung = loaded.animal.getDungImage();
    ASSERT_NE(dung, kImageIndexUndefined);
    const auto shadow = loaded.animal.getShadowImage();
    ASSERT_TRUE(shadow == kImageIndexUndefined || shadow == dung + 1) << "the shadow follows the dung pile";
    // the zoom sets follow every zoom-0 image: the dung pile and shadow, or an animation appended after them (D-3610)
    const auto zoom1Base = std::max((shadow == kImageIndexUndefined ? dung : shadow) + 1, firstImage + TruthTableEnd(images));
    const auto zoom2Base = zoom1Base + static_cast<ImageIndex>(count);
    // an exhibit-house species appends its display icon after the zoom sets (M26)
    // from the raw object JSON, so a missing icon image fails here; the icon is the object's last image
    const auto declaresIcon = CommittedObjectDeclaresDisplayIcon(GetParam());
    const auto iconImages = declaresIcon ? 1u : 0u;
    const auto imageCount = loaded.animal.GetImageTable().GetCount();
    EXPECT_EQ(imageCount, (zoom2Base - firstImage) + count + iconImages);
    if (declaresIcon)
    {
        ASSERT_TRUE(loaded.animal.getSpecies().display.has_value());
        EXPECT_EQ(loaded.animal.getSpecies().display->icon, imageCount - 1);
    }

    for (size_t i = 0; i < count; i++)
    {
        SCOPED_TRACE("image " + std::to_string(i));
        const auto image = firstImage + TruthIndex(images, i);
        const auto zoom1 = ZoomVariant(image);
        ASSERT_TRUE(zoom1.has_value());
        EXPECT_EQ(*zoom1, zoom1Base + i);
        const auto zoom2 = ZoomVariant(*zoom1);
        ASSERT_TRUE(zoom2.has_value());
        EXPECT_EQ(*zoom2, zoom2Base + i);
        EXPECT_FALSE(ZoomVariant(*zoom2).has_value());

        EXPECT_TRUE(SamePixels(DrawAtAnchor(image, ZoomLevel{ 1 }), DrawAtAnchor(*zoom1)));
        EXPECT_TRUE(SamePixels(DrawAtAnchor(image, ZoomLevel{ 2 }), DrawAtAnchor(*zoom2)));
        EXPECT_FALSE(OpaqueExtent(DrawAtAnchor(*zoom2)).empty());
    }
}

// A JSON zoom offset that leaves the object's own image table is dropped (the engine downscales instead), so a bad
// object can never draw another object's sprite; offsets inside the table keep working.
class ZooSpriteZoom : public ZooTestFixture
{
};

TEST_F(ZooSpriteZoom, OffsetOutsideTheImageTableIsDropped)
{
    const auto source = std::filesystem::path(CommittedObjectJsonPath("zoo.animal.capybara")).parent_path();
    const auto dir = std::filesystem::temp_directory_path() / "zoo-zoom-offset-outside";
    std::filesystem::remove_all(dir);
    std::filesystem::copy(source, dir, std::filesystem::copy_options::recursive);
    auto root = Json::ReadFromFile((dir / "object.json").string());
    root["images"][0]["zoom"] = 100000;  // before the table
    root["images"][1]["zoom"] = -100000; // past its end
    Json::WriteToFile((dir / "object.json").string(), root);

    ScopedGraphics graphics;
    auto object = ObjectFactory::CreateObjectFromJsonFile((dir / "object.json").string(), true);
    ASSERT_NE(object, nullptr);
    auto& animal = static_cast<AnimalObject&>(*object);
    animal.Load();
    const auto first = animal.getImage(AnimalAnimation::walk, 0, 0);
    EXPECT_FALSE(ZoomVariant(first).has_value());
    EXPECT_FALSE(ZoomVariant(first + 1).has_value());
    EXPECT_TRUE(ZoomVariant(first + 2).has_value());
    animal.Unload();
    object.reset();
    std::filesystem::remove_all(dir);
}

INSTANTIATE_TEST_SUITE_P(
    EverySpecies, ZooSpriteAnchor, testing::ValuesIn(kSpeciesObjectIds),
    [](const testing::TestParamInfo<std::string_view>& info) {
        return std::string(info.param.substr(info.param.rfind('.') + 1));
    });
