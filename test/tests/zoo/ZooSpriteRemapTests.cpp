/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Recolour masks (M10, D-2003, D-2012): pixels the art pipeline renders from a remap material land in that
// channel's palette range and no other pixel does, so the engine recolours exactly the masked part of a sprite.
// Checked absolutely: the masked region of the fixture cube is where its masked half projects.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <openrct2/OpenRCT2.h>
#include <openrct2/drawing/Colour.h>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/PaletteMap.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/WallSceneryEntry.h>
#include <openrct2/zoo/object/AnimalObject.h>

#include <string>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kCanvas = 200;
    constexpr int32_t kAnchor = kCanvas / 2;
    constexpr std::string_view kRemapCube = "zoo.test.remap_cube";
    constexpr std::string_view kZookeeperAnimations = "zoo.peep_animations.zookeeper";
    constexpr std::string_view kVetAnimations = "zoo.peep_animations.vet";

    // Palette remap ranges (ImageImporter.cpp GetPaletteIndexType).
    struct Range
    {
        uint8_t first, last;
        bool contains(uint8_t index) const
        {
            return index >= first && index <= last;
        }
    };
    constexpr Range kPrimary{ 243, 254 };
    constexpr std::array<Range, 3> kRemapRanges = { kPrimary, Range{ 202, 213 }, Range{ 46, 57 } };
    constexpr uint8_t kRampLength = 12;
    // Normal 12-shade ramps the colour palettes map onto: red and light blue.
    constexpr uint8_t kRedRamp = 166;
    constexpr uint8_t kBlueRamp = 130;
    // A special index no sprite can use (ImageImporter only writes normal or remap indices).
    constexpr uint8_t kMarker = 1;

    using Canvas = std::array<std::array<uint8_t, kCanvas>, kCanvas>;

    // A palette map as GetPaletteMapForColour builds one for a primary colour: the primary range onto `ramp`,
    // identity elsewhere. Headless tests do not load g1, where the real colour maps live.
    struct PrimaryPalette
    {
        std::array<Drawing::PaletteIndex, 256> data{};
        explicit PrimaryPalette(uint8_t ramp)
        {
            for (size_t i = 0; i < data.size(); i++)
                data[i] = static_cast<Drawing::PaletteIndex>(i);
            for (uint8_t k = 0; k < kRampLength; k++)
                data[kPrimary.first + k] = static_cast<Drawing::PaletteIndex>(ramp + k);
        }
        // Every remap range onto kMarker: drawn marker pixels are the sprite's remap pixels.
        static PrimaryPalette Marker()
        {
            PrimaryPalette palette(kRedRamp);
            for (const auto& range : kRemapRanges)
                for (int32_t i = range.first; i <= range.last; i++)
                    palette.data[i] = static_cast<Drawing::PaletteIndex>(kMarker);
            return palette;
        }
        Drawing::PaletteMap map()
        {
            return Drawing::PaletteMap(std::span<Drawing::PaletteIndex>(data));
        }
    };

    Canvas Draw(ImageIndex image, Drawing::PaletteMap paletteMap)
    {
        Canvas canvas{};
        Drawing::RenderTarget rt = {
            .bits = reinterpret_cast<Drawing::PaletteIndex*>(&canvas[0][0]),
            .x = -kAnchor,
            .y = -kAnchor,
            .width = kCanvas,
            .height = kCanvas,
            .pitch = 0,
            .zoom_level = ZoomLevel{ 0 },
        };
        // The blitter applies a palette map only to an image flagged with a primary colour (the paint code's
        // WithPrimary); which colour does not matter, the map passed here is the one used.
        GfxDrawSpritePaletteSetSoftware(rt, ImageId(image).WithPrimary(Drawing::Colour::black), { 0, 0 }, paletteMap);
        return canvas;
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

    struct LoadedObject
    {
        std::unique_ptr<Object> object;
        explicit LoadedObject(const std::string& path)
            : object(ObjectFactory::CreateObjectFromJsonFile(path, true))
        {
            if (object != nullptr)
                object->Load();
        }
        ~LoadedObject()
        {
            if (object != nullptr)
                object->Unload();
        }
    };
} // namespace

class ZooSpriteRemap : public ZooTestFixture
{
};

// The fixture is a 16-unit cube on the anchor whose upper half (z 8..16) is a primary-remap material and lower half a
// plain one. Drawn with two different primary colours, exactly the upper half changes: its pixels are those above the
// projected z = 8 edge, sy < -|sx| / 2 (anchor relative, rotation 0), within 1 px.
TEST_F(ZooSpriteRemap, PrimaryRecoloursOnlyMaskedPixels)
{
    ScopedGraphics graphics;
    LoadedObject loaded(FixtureObjectJsonPath(kRemapCube));
    ASSERT_NE(loaded.object, nullptr);
    const auto image = loaded.object->GetBaseImageId();
    ASSERT_NE(image, kImageIndexUndefined);

    PrimaryPalette red(kRedRamp), blue(kBlueRamp);
    const auto inRed = Draw(image, red.map());
    const auto inBlue = Draw(image, blue.map());
    int32_t masked = 0, unmasked = 0;
    for (int32_t y = 0; y < kCanvas; y++)
    {
        for (int32_t x = 0; x < kCanvas; x++)
        {
            const auto a = inRed[y][x], b = inBlue[y][x];
            ASSERT_EQ(a == 0, b == 0) << "the silhouette does not depend on the colour";
            if (a == 0)
                continue;
            const double sx = x - kAnchor + 0.5, sy = y - kAnchor + 0.5;
            const double edge = -std::abs(sx) / 2.0;
            SCOPED_TRACE("pixel (" + std::to_string(x - kAnchor) + ", " + std::to_string(y - kAnchor) + ")");
            if (a != b)
            {
                masked++;
                EXPECT_EQ(a - kRedRamp, b - kBlueRamp) << "same shade of each colour";
                EXPECT_LT(sy, edge + 1.0) << "recoloured below the masked half";
            }
            else
            {
                unmasked++;
                EXPECT_GT(sy, edge - 1.0) << "not recoloured inside the masked half";
            }
        }
    }
    EXPECT_GE(masked, 4);
    EXPECT_GE(unmasked, 4);
}

// A staff uniform is a primary mask (D-2005), so the staff colour recolours it, and only it: every image has
// recoloured pixels, each the same shade of either colour, and at zoom 0 none lies in the bottom `legShare` of the
// silhouette (the legs and boots below the uniform). With `skirtShare`, the uniform also reaches below that share of
// the silhouette in most zoom-0 images (a long coat, not a shirt).
static void ExpectUniformRecolours(std::string_view objectId, double legShare, double skirtShare = 0.0)
{
    ScopedGraphics graphics;
    LoadedObject loaded(CommittedObjectJsonPath(objectId));
    ASSERT_NE(loaded.object, nullptr);
    const auto base = loaded.object->GetBaseImageId();
    const auto count = loaded.object->GetImageTable().GetCount();
    ASSERT_EQ(count % 3, 0u) << "zoom 0, 1 and 2 sets of equal size (D-2004)";
    PrimaryPalette red(kRedRamp), blue(kBlueRamp);
    uint32_t longUniform = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        SCOPED_TRACE("image " + std::to_string(i));
        const auto inRed = Draw(base + i, red.map());
        const auto inBlue = Draw(base + i, blue.map());
        int32_t top = kCanvas, bottom = -1;
        for (int32_t y = 0; y < kCanvas; y++)
            for (int32_t x = 0; x < kCanvas; x++)
                if (inRed[y][x] != 0)
                {
                    top = std::min(top, y);
                    bottom = std::max(bottom, y);
                }
        ASSERT_GE(bottom, top) << "image draws nothing";
        const double legsFrom = bottom + 1 - legShare * (bottom + 1 - top);
        const double skirtFrom = bottom + 1 - skirtShare * (bottom + 1 - top);
        int32_t masked = 0;
        int32_t lowestMasked = -1;
        for (int32_t y = 0; y < kCanvas; y++)
        {
            for (int32_t x = 0; x < kCanvas; x++)
            {
                const auto a = inRed[y][x], b = inBlue[y][x];
                ASSERT_EQ(a == 0, b == 0) << "the silhouette does not depend on the colour";
                if (a == 0 || a == b)
                    continue;
                masked++;
                lowestMasked = std::max(lowestMasked, y);
                EXPECT_EQ(a - kRedRamp, b - kBlueRamp) << "same shade of each colour";
                if (i < count / 3)
                    EXPECT_LT(y, legsFrom) << "recoloured pixel in the legs at (" << x - kAnchor << ", " << y - kAnchor << ")";
            }
        }
        EXPECT_GT(masked, 0) << "no uniform pixel";
        if (i < count / 3 && lowestMasked >= skirtFrom)
            longUniform++;
    }
    if (skirtShare > 0.0)
        EXPECT_GE(longUniform * 2, count / 3) << "the uniform reaches the lower body in most zoom-0 images";
}


// The keeper's shirt and cap (D-2005): the hips are at 12 of the model's 30 units (0.4), so nothing below 0.3.
TEST_F(ZooSpriteRemap, KeeperShirtRecolours)
{
    ExpectUniformRecolours(kZookeeperAnimations, 0.3);
}

// The vet's long coat and cap (D-2113): the coat reaches below the knees, so only the shins and shoes (0.15) are free
// of the staff colour, and it reaches below 0.35 of the silhouette (the keeper's shirt stops at 0.4: told apart).
TEST_F(ZooSpriteRemap, VetUniformRecolours)
{
    ExpectUniformRecolours(kVetAnimations, 0.15, 0.35);
}

// Fences (D-2003, D-2009): the recolourable fences carry a primary mask in every image and a default colour, so the
// colour a wall stores recolours its rails, paint, frame, rope or lashing; the dry-stone wall has no mask at all.
TEST_F(ZooSpriteRemap, FenceRecolours)
{
    struct Fence
    {
        std::string_view id;
        bool recolourable;
    };
    constexpr std::array<Fence, 6> kFences = { {
        { "zoo.wall.fence_wood", true },
        { "zoo.wall.fence_steel", true },
        { "zoo.wall.fence_gate", true },
        { "zoo.wall.fence_rope", true },
        { "zoo.wall.fence_bamboo", true },
        { "zoo.wall.fence_stone", false },
    } };
    constexpr int32_t kMinMaskedPx = 4;
    ScopedGraphics graphics;
    PrimaryPalette red(kRedRamp), blue(kBlueRamp);
    auto marker = PrimaryPalette::Marker();
    for (const auto& fence : kFences)
    {
        SCOPED_TRACE(std::string(fence.id));
        LoadedObject loaded(CommittedObjectJsonPath(fence.id));
        ASSERT_NE(loaded.object, nullptr);
        const auto* entry = static_cast<const WallSceneryEntry*>(loaded.object->GetLegacyData());
        ASSERT_NE(entry, nullptr);
        EXPECT_EQ(entry->flags.has(WallSceneryFlag::hasPrimaryColour), fence.recolourable);
        if (fence.recolourable)
            EXPECT_NE(entry->defaultPrimaryColour.value_or(Drawing::Colour::black), Drawing::Colour::black)
                << "a default colour that keeps the look";
        const auto base = loaded.object->GetBaseImageId();
        const auto count = loaded.object->GetImageTable().GetCount();
        ASSERT_GT(count, 0u);
        for (uint32_t i = 0; i < count; i++)
        {
            SCOPED_TRACE("image " + std::to_string(i));
            if (!fence.recolourable)
            {
                const auto canvas = Draw(base + i, marker.map());
                int32_t marked = 0;
                for (const auto& row : canvas)
                    for (const auto pixel : row)
                        marked += pixel == kMarker ? 1 : 0;
                EXPECT_EQ(marked, 0);
                continue;
            }
            const auto inRed = Draw(base + i, red.map());
            const auto inBlue = Draw(base + i, blue.map());
            int32_t masked = 0;
            for (int32_t y = 0; y < kCanvas; y++)
            {
                for (int32_t x = 0; x < kCanvas; x++)
                {
                    const auto a = inRed[y][x], b = inBlue[y][x];
                    ASSERT_EQ(a == 0, b == 0) << "the silhouette does not depend on the colour";
                    if (a == b)
                        continue;
                    masked++;
                    EXPECT_EQ(a - kRedRamp, b - kBlueRamp) << "same shade of each colour";
                }
            }
            EXPECT_GE(masked, kMinMaskedPx);
        }
    }
}

// Animals keep their identity colours (D-2003): no animal image, at any zoom, has a pixel in any remap range.
TEST_F(ZooSpriteRemap, AnimalsHaveNoRemapPixels)
{
    ScopedGraphics graphics;
    auto marker = PrimaryPalette::Marker();
    const auto countMarked = [](const Canvas& canvas) {
        int32_t marked = 0;
        for (const auto& row : canvas)
            for (const auto pixel : row)
                marked += pixel == kMarker ? 1 : 0;
        return marked;
    };
    {
        // Not vacuous: the same map finds the fixture cube's remap pixels.
        LoadedObject fixture(FixtureObjectJsonPath(kRemapCube));
        ASSERT_NE(fixture.object, nullptr);
        EXPECT_GT(countMarked(Draw(fixture.object->GetBaseImageId(), marker.map())), 0);
    }
    for (const auto id : kSpeciesObjectIds)
    {
        SCOPED_TRACE(std::string(id));
        LoadedObject loaded(CommittedObjectJsonPath(id));
        ASSERT_NE(loaded.object, nullptr);
        const auto base = loaded.object->GetBaseImageId();
        const auto count = loaded.object->GetImageTable().GetCount();
        ASSERT_GT(count, 0u);
        for (uint32_t i = 0; i < count; i++)
        {
            EXPECT_EQ(countMarked(Draw(base + i, marker.map())), 0) << "image " << i;
        }
    }
}
