// ZOO_NO_RCT2 base graphics: the g1 entries and ObjData images a minimal park draws must be filled by the
// open set, anchored where the paint code puts them (Paint.Surface.cpp, Paint.Path.cpp, Paint.Staff.cpp).
// Expectations are computed here from the engine's projection, not read back from the generator.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <openrct2/Context.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/SpriteIds.h>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/PaletteIndex.h>
#include <openrct2/drawing/PaletteMap.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/opendata/BaseGraphics.h>
#include <openrct2/opendata/OpenDataRuntime.h>
#include <string>
#include <utility>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::OpenData;
using namespace OpenRCT2::ZooTest;

namespace
{
    // rct2.terrain_surface.grass: 23 entries x 19 slope images (entry 0..2 at 1915, 3..22 at 2663).
    constexpr uint32_t kGrassFirstEntry = 1915;
    constexpr uint32_t kGrassLaterEntries = 2663;
    constexpr uint32_t kImagesPerEntry = 19;
    constexpr uint32_t kEdgeRockBase = 1579;
    constexpr uint32_t kGuestFirst = 6409, kGuestLast = 11228;
    constexpr uint32_t kGuestWalkingNormal = 6409;
    constexpr uint32_t kHandymanFirst = 11261, kHandymanLast = 11440;
    constexpr int32_t kTarmacImages = 51;
    constexpr uint32_t kSelectionCorner = 3043, kSelectionEdge = 3062, kSelectionQuarter = 3081;
    constexpr uint32_t kToolbarFirst = 5597, kToolbarLast = 5634; // SPR_TOOLBAR_PAUSE .. SPR_TOOLBAR_CLEAR_SCENERY pressed
    constexpr uint32_t kFlatFirst = 5160, kFlatLast = 5197;       // SPR_PREVIOUS .. SPR_PARK_ENTRANCE
    // Tab frames and the first frame of each tab icon animation (SPR_TAB_*_0) the zoo windows use.
    constexpr uint32_t kTabImages[] = { 5198, 5199, 5200, 5201, 5205, 5221, 5229, 5237, 5245, 5253, 5261, 5269,
                                        5277, 5319, 5326, 5327, 5335, 5351, 5367, 5375, 5391, 5407, 5423, 5442,
                                        5459, 5463, 5466, 5467, 5468, 5511, 5527, 5528, 5530, 5568 };
    constexpr uint32_t kResizeGrip = 5058;
    constexpr int kSlopeImageSeenEdgeOn = 16; // slope 27's surface projects to a line: nothing to draw
    constexpr double kTolerancePx = 1.0;

    // Engine projection (Viewport.cpp Translate3DTo2DWithZ): screen = (y - x, (x + y) / 2 - z).
    struct Screen
    {
        double x, y;
    };
    Screen Project(double x, double y, double z)
    {
        return { y - x, (x + y) / 2.0 - z };
    }

    struct Box
    {
        double x0, y0, x1, y1;
    };
    Box BoxOf(const std::vector<Screen>& points)
    {
        Box b{ 1e9, 1e9, -1e9, -1e9 };
        for (const auto& p : points)
        {
            b.x0 = std::min(b.x0, p.x);
            b.y0 = std::min(b.y0, p.y);
            b.x1 = std::max(b.x1, p.x);
            b.y1 = std::max(b.y1, p.y);
        }
        return b;
    }

    void ExpectSpriteBox(const G1Element& e, const Box& expected, const std::string& what)
    {
        SCOPED_TRACE(what);
        EXPECT_NEAR(e.xOffset, expected.x0, kTolerancePx);
        EXPECT_NEAR(e.yOffset, expected.y0, kTolerancePx);
        EXPECT_NEAR(e.xOffset + e.width, expected.x1, kTolerancePx);
        EXPECT_NEAR(e.yOffset + e.height, expected.y1, kTolerancePx);
    }

    class ScopedEnv
    {
    public:
        ScopedEnv(const char* name, const std::string& value)
            : _name(name)
        {
            if (const char* old = std::getenv(name))
                _old = old, _hadOld = true;
#ifdef _WIN32
            _putenv_s(name, value.c_str());
#else
            setenv(name, value.c_str(), 1);
#endif
        }
        ~ScopedEnv()
        {
#ifdef _WIN32
            _putenv_s(_name, _hadOld ? _old.c_str() : "");
#else
            if (_hadOld)
                setenv(_name, _old.c_str(), 1);
            else
                unsetenv(_name);
#endif
        }

    private:
        const char* _name;
        std::string _old;
        bool _hadOld{};
    };

    bool IsFilled(const G1Element* e)
    {
        return e != nullptr && e->width > 0 && e->height > 0;
    }

    // A palette-index canvas centred on the paint origin, big enough for one tile's sprite.
    constexpr int32_t kCanvasHalf = 64;
    constexpr int32_t kCanvasSize = kCanvasHalf * 2;
    using Canvas = std::vector<Drawing::PaletteIndex>;

    // Draws g1 `image` with its anchor at `at` (canvas coordinates, origin in the middle), with no remap.
    // At a zoom level the canvas holds zoomed pixels: canvas pixel (i, j) shows world pixel (i, j) * 2^zoom.
    void DrawAt(Canvas& canvas, ImageIndex image, ScreenCoordsXY at, ZoomLevel zoom = ZoomLevel{ 0 })
    {
        Drawing::RenderTarget rt = {
            .bits = canvas.data(),
            .x = -kCanvasHalf,
            .y = -kCanvasHalf,
            .width = kCanvasSize,
            .height = kCanvasSize,
            .pitch = 0,
            .zoom_level = zoom,
        };
        GfxDrawSpritePaletteSetSoftware(rt, ImageId(image), at, Drawing::PaletteMap::GetDefault());
    }

    // Draws g1 `image` at the paint origin, as painting a tile does.
    Canvas DrawAtOrigin(ImageIndex image)
    {
        Canvas canvas(kCanvasSize * kCanvasSize, Drawing::PaletteIndex::transparent);
        DrawAt(canvas, image, { 0, 0 });
        return canvas;
    }

    using Polygon = std::vector<Screen>;

    // Inclusive point-in-convex-polygon (either winding).
    bool Inside(const Polygon& poly, Screen p)
    {
        bool hasPositive = false, hasNegative = false;
        for (size_t i = 0; i < poly.size(); i++)
        {
            const auto& a = poly[i];
            const auto& b = poly[(i + 1) % poly.size()];
            const double cross = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
            hasPositive |= cross > 1e-9;
            hasNegative |= cross < -1e-9;
        }
        return !(hasPositive && hasNegative);
    }

    double DistanceToSegment(Screen p, Screen a, Screen b)
    {
        const double dx = b.x - a.x, dy = b.y - a.y;
        const double t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
        return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
    }

    bool SamePoint(Screen a, Screen b)
    {
        return std::abs(a.x - b.x) < 1e-6 && std::abs(a.y - b.y) < 1e-6;
    }

    // Edges of the union's outline: polygon edges no other polygon shares.
    std::vector<std::pair<Screen, Screen>> OutlineEdges(const std::vector<Polygon>& polys)
    {
        std::vector<std::pair<Screen, Screen>> outline;
        for (size_t i = 0; i < polys.size(); i++)
        {
            for (size_t e = 0; e < polys[i].size(); e++)
            {
                const auto a = polys[i][e], b = polys[i][(e + 1) % polys[i].size()];
                bool shared = false;
                for (size_t j = 0; j < polys.size() && !shared; j++)
                {
                    for (size_t f = 0; j != i && f < polys[j].size() && !shared; f++)
                    {
                        const auto c = polys[j][f], d = polys[j][(f + 1) % polys[j].size()];
                        shared = (SamePoint(a, c) && SamePoint(b, d)) || (SamePoint(a, d) && SamePoint(b, c));
                    }
                }
                if (!shared)
                    outline.emplace_back(a, b);
            }
        }
        return outline;
    }

    Polygon TileDiamond(double x, double y, double z)
    {
        return { Project(x, y, z), Project(x, y + 32, z), Project(x + 32, y + 32, z), Project(x + 32, y, z) };
    }

    ScreenCoordsXY PaintPosition(int32_t x, int32_t y, int32_t z)
    {
        // Translate3DTo2DWithZ, rotation 0, in integers as the engine computes it.
        return { y - x, (x + y) / 2 - z };
    }
} // namespace

class ZooBaseGraphics : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        // GfxGetG1Element asserts on headless (no graphics) instances; this suite reads g1 on purpose.
        gOpenRCT2NoGraphics = false;
    }
    void TearDown() override
    {
        GfxUnloadG1();
        gOpenRCT2NoGraphics = true;
        ZooTestFixture::TearDown();
    }
};

TEST_F(ZooBaseGraphics, NoRct2ModeFillsEveryG1EntryAMinimalParkDraws)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));

    auto expectFilled = [](uint32_t index, const std::string& what) {
        EXPECT_TRUE(IsFilled(GfxGetG1Element(static_cast<ImageIndex>(index)))) << what << " g1[" << index << "] is blank";
    };
    expectFilled(5579, "grass icon");
    for (uint32_t entry = 0; entry < 23; entry++)
    {
        const auto first = entry < 3 ? kGrassFirstEntry + entry * kImagesPerEntry
                                     : kGrassLaterEntries + (entry - 3) * kImagesPerEntry;
        for (uint32_t offset = 0; offset < kImagesPerEntry; offset++)
        {
            if (offset == kSlopeImageSeenEdgeOn)
                continue;
            expectFilled(first + offset, "grass entry " + std::to_string(entry) + " slope " + std::to_string(offset));
        }
    }
    for (uint32_t i = 0; i < 10; i++)
        expectFilled(kEdgeRockBase + i, "rock edge " + std::to_string(i));
    for (uint32_t i = kGuestFirst; i <= kGuestLast; i++)
        expectFilled(i, "guest animation");
    for (uint32_t i = kHandymanFirst; i <= kHandymanLast; i++)
        expectFilled(i, "handyman animation");
}

// M13 (D-2304): every UI sprite the walks drew with no open replacement (docs/zoo/audit/m13-baseline.json, from
// tools/zoo-art/sprite_audit.py over the m2..m12 tours) is filled now, or listed as deliberately blank.
TEST_F(ZooBaseGraphics, OpenSetCoversAuditWidgetMisses)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));

    const auto baseline = Json::ReadFromFile(std::string(ZOO_SOURCE_DATA_DIR) + "/../../docs/zoo/audit/m13-baseline.json");
    ASSERT_TRUE(baseline.contains("missing"));
    size_t widgets = 0;
    for (const auto& entry : baseline.at("missing"))
    {
        if (entry.at("kind") != "g1" || entry.at("surface") != "widget")
            continue;
        widgets++;
        const auto index = entry.at("index").get<uint32_t>();
        EXPECT_TRUE(IsOpenG1(index) || IsIntentionallyBlank(index))
            << "g1[" << index << "] " << entry.value("symbol", std::string("?")) << " is still blank in " << entry.at("contexts").dump();
    }
    EXPECT_GT(widgets, 0u) << "the baseline lists no widget misses: it was taken after the fix, or is empty";
}

TEST_F(ZooBaseGraphics, NoRct2ModeServesTarmacSurfaceForObjDataRefs)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));

    for (int32_t i = 0; i < kTarmacImages; i++)
        EXPECT_TRUE(IsFilled(FindObjDataImage("TARMAC.DAT", i))) << "TARMAC.DAT[" << i << "]";
    EXPECT_EQ(FindObjDataImage("TARMAC.DAT", kTarmacImages), nullptr);
    EXPECT_EQ(FindObjDataImage("NOSUCH.DAT", 0), nullptr);
}

TEST_F(ZooBaseGraphics, SpritesSitWhereThePaintCodePutsThem)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));

    // Flat grass: painted at the tile origin (world 0,0 at the tile's z); the diamond of the four corners.
    ExpectSpriteBox(
        *GfxGetG1Element(static_cast<ImageIndex>(kGrassLaterEntries)),
        BoxOf({ Project(0, 0, 0), Project(32, 0, 0), Project(0, 32, 0), Project(32, 32, 0) }), "flat grass");

    // Rock edge, straight face: z 0..16 on x = 32 (bottom-left, painted at (30,0)) / y = 32 (bottom-right, at (0,30)).
    const auto origin = [](double x, double y) { return Project(x, y, 0); };
    auto edgeBox = [&](Screen o, std::vector<Screen> corners) {
        for (auto& c : corners)
            c = { c.x - o.x, c.y - o.y };
        return BoxOf(corners);
    };
    ExpectSpriteBox(
        *GfxGetG1Element(static_cast<ImageIndex>(kEdgeRockBase)),
        edgeBox(
            origin(30, 0), { Project(32, 0, 0), Project(32, 32, 0), Project(32, 0, 16), Project(32, 32, 16) }),
        "bottom-left edge");
    ExpectSpriteBox(
        *GfxGetG1Element(static_cast<ImageIndex>(kEdgeRockBase + 5)),
        edgeBox(
            origin(0, 30), { Project(0, 32, 0), Project(32, 32, 0), Project(0, 32, 16), Project(32, 32, 16) }),
        "bottom-right edge");

    // Tarmac, east-west straight (edges -x and +x, index 5): the 26-wide plate [3,29] extended to both tile edges.
    ExpectSpriteBox(
        *FindObjDataImage("TARMAC.DAT", 5),
        BoxOf({ Project(0, 3, 0), Project(32, 3, 0), Project(0, 29, 0), Project(32, 29, 0) }), "tarmac straight");

    // Peeps stand on the entity position: feet on the anchor (bottom row just above y = 0), centred on x.
    for (uint32_t index : { kGuestWalkingNormal, kGuestWalkingNormal + 5, kHandymanFirst + 2 })
    {
        const auto* peep = GfxGetG1Element(static_cast<ImageIndex>(index));
        ASSERT_TRUE(IsFilled(peep));
        EXPECT_NEAR(peep->yOffset + peep->height, 0, kTolerancePx) << "g1[" << index << "] feet";
        EXPECT_NEAR(peep->xOffset + peep->width / 2.0, 0, kTolerancePx) << "g1[" << index << "] centred";
        EXPECT_GE(peep->height, 12);
        EXPECT_LE(peep->height, 24);
    }
}

TEST_F(ZooBaseGraphics, NoRct2ModeFillsTheUiIcons)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));

    auto expectFilledIn = [](uint32_t index, int width, int height, const std::string& what) {
        const auto* e = GfxGetG1Element(static_cast<ImageIndex>(index));
        ASSERT_TRUE(IsFilled(e)) << what << " g1[" << index << "] is blank";
        // The UI draws these at the widget's top-left, so the glyph must sit inside the widget.
        EXPECT_GE(e->xOffset, 0) << what << " g1[" << index << "]";
        EXPECT_GE(e->yOffset, 0) << what << " g1[" << index << "]";
        EXPECT_LE(e->xOffset + e->width, width) << what << " g1[" << index << "]";
        EXPECT_LE(e->yOffset + e->height, height) << what << " g1[" << index << "]";
    };
    for (uint32_t i = 0; i < kImagesPerEntry; i++)
        for (uint32_t base : { kSelectionCorner, kSelectionEdge, kSelectionQuarter })
            ASSERT_TRUE(IsFilled(GfxGetG1Element(static_cast<ImageIndex>(base + i)))) << "selection g1[" << base + i << "]";
    for (uint32_t i = kToolbarFirst; i <= kToolbarLast; i++)
        expectFilledIn(i, 30, 27, "toolbar");
    for (uint32_t i = kFlatFirst; i <= kFlatLast; i++)
        expectFilledIn(i, 24, 24, "button icon");
    for (uint32_t i : kTabImages)
        expectFilledIn(i, 31, 27, "tab");
    ASSERT_TRUE(IsFilled(GfxGetG1Element(static_cast<ImageIndex>(kResizeGrip)))) << "resize grip";
}

TEST_F(ZooBaseGraphics, SelectionOutlinesFollowTheTileSurface)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));

    // Corner heights (top, right, bottom, left) in 16 z steps per slope image offset (Paint.Surface.cpp Byte97B444).
    constexpr int heights[kImagesPerEntry][4] = { { 0, 0, 0, 0 }, { 0, 0, 0, 1 }, { 0, 0, 1, 0 }, { 0, 0, 1, 1 },
                                                  { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 1, 0 }, { 0, 1, 1, 1 },
                                                  { 1, 0, 0, 0 }, { 1, 0, 0, 1 }, { 1, 0, 1, 0 }, { 1, 0, 1, 1 },
                                                  { 1, 1, 0, 0 }, { 1, 1, 0, 1 }, { 1, 1, 1, 0 }, { 1, 1, 1, 1 },
                                                  { 0, 1, 2, 1 }, { 1, 0, 1, 2 }, { 1, 2, 1, 0 } };
    for (uint32_t i = 0; i < kImagesPerEntry; i++)
    {
        // Painted at the tile origin: the outline spans the four projected corners (top (0,0), right (0,32),
        // bottom (32,32), left (32,0)).
        const auto& h = heights[i];
        const auto expected = BoxOf(
            { Project(0, 0, h[0] * 16), Project(0, 32, h[1] * 16), Project(32, 32, h[2] * 16), Project(32, 0, h[3] * 16) });
        for (uint32_t base : { kSelectionCorner, kSelectionEdge, kSelectionQuarter })
        {
            const auto* e = GfxGetG1Element(static_cast<ImageIndex>(base + i));
            ASSERT_TRUE(IsFilled(e));
            // A surface seen edge-on projects to a one pixel line: allow its height.
            ExpectSpriteBox(*e, { expected.x0, expected.y0, expected.x1, std::max(expected.y1, expected.y0 + 1) },
                "selection g1[" + std::to_string(base + i) + "] slope image " + std::to_string(i));
        }
    }
}

// Paint.TileElement.cpp BlankTilesPaint draws SPR_BLANK_TILE on every tile beyond the map edge, as a flat surface
// at z 16. Without it nothing repaints there, and closed windows leave trails. It must cover exactly a flat tile,
// every pixel opaque black (palette 10, the darkest colour an image can use; 0-9 are reserved).
TEST_F(ZooBaseGraphics, BlankTileIsAnOpaqueBlackFlatTile)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));

    const auto* blank = GfxGetG1Element(static_cast<ImageIndex>(SPR_BLANK_TILE));
    ASSERT_TRUE(IsFilled(blank)) << "the open g1 has no blank tile";
    ExpectSpriteBox(
        *blank, BoxOf({ Project(0, 0, 0), Project(32, 0, 0), Project(0, 32, 0), Project(32, 32, 0) }), "blank tile");

    const auto flat = DrawAtOrigin(static_cast<ImageIndex>(kGrassLaterEntries));
    const auto drawn = DrawAtOrigin(static_cast<ImageIndex>(SPR_BLANK_TILE));
    size_t covered = 0;
    for (size_t i = 0; i < flat.size(); i++)
    {
        const bool inTile = flat[i] != Drawing::PaletteIndex::transparent;
        const auto x = static_cast<int32_t>(i % kCanvasSize) - kCanvasHalf;
        const auto y = static_cast<int32_t>(i / kCanvasSize) - kCanvasHalf;
        if (inTile)
        {
            covered++;
            ASSERT_EQ(drawn[i], Drawing::PaletteIndex::pi10) << "pixel (" << x << ", " << y << ") inside the tile";
        }
        else
            ASSERT_EQ(drawn[i], Drawing::PaletteIndex::transparent) << "pixel (" << x << ", " << y << ") outside the tile";
    }
    EXPECT_GT(covered, 0u);
}

namespace
{
    // A cliff at the map's front corner, painted as Paint.Surface.cpp paints it: a flat tile at z 48, two 16-z rock
    // faces on each bottom edge (ViewportSurfaceDrawTileSideBottom, painted at (30,0,z) and (0,30,z)) down to z 16,
    // and the blank tile (z 16) on the three tiles beyond the edge. Returns every canvas pixel inside the ideal
    // surface, faces and ground, more than 1 px (at that zoom) from the composite's outline, that nothing covers.
    std::vector<ScreenCoordsXY> CliffGaps(ZoomLevel zoom)
    {
        constexpr int32_t kSurfaceZ = 48, kGroundZ = 16, kFaceStep = 16;
        constexpr uint32_t kBottomRightFaces = 5; // EDGE_BOTTOMRIGHT image offset
        Canvas canvas(kCanvasSize * kCanvasSize, Drawing::PaletteIndex::transparent);
        std::vector<Polygon> ideal;

        DrawAt(canvas, static_cast<ImageIndex>(kGrassLaterEntries), PaintPosition(0, 0, kSurfaceZ), zoom);
        ideal.push_back(TileDiamond(0, 0, kSurfaceZ));
        for (int32_t z = kGroundZ; z < kSurfaceZ; z += kFaceStep)
        {
            DrawAt(canvas, static_cast<ImageIndex>(kEdgeRockBase), PaintPosition(30, 0, z), zoom);
            ideal.push_back(
                { Project(32, 0, z), Project(32, 32, z), Project(32, 32, z + kFaceStep), Project(32, 0, z + kFaceStep) });
            DrawAt(canvas, static_cast<ImageIndex>(kEdgeRockBase + kBottomRightFaces), PaintPosition(0, 30, z), zoom);
            ideal.push_back(
                { Project(0, 32, z), Project(32, 32, z), Project(32, 32, z + kFaceStep), Project(0, 32, z + kFaceStep) });
        }
        for (const auto [x, y] : { std::pair{ 32, 0 }, std::pair{ 0, 32 }, std::pair{ 32, 32 } })
        {
            DrawAt(canvas, static_cast<ImageIndex>(SPR_BLANK_TILE), PaintPosition(x, y, kGroundZ), zoom);
            ideal.push_back(TileDiamond(x, y, kGroundZ));
        }

        // Canvas pixel (i, j) samples world pixel (i, j) * scale; tolerance is one canvas pixel.
        const double scale = zoom.ApplyTo(1);
        const auto outline = OutlineEdges(ideal);
        std::vector<ScreenCoordsXY> gaps;
        for (int32_t py = -kCanvasHalf; py < kCanvasHalf; py++)
        {
            for (int32_t px = -kCanvasHalf; px < kCanvasHalf; px++)
            {
                const Screen sample{ px * scale + 0.5, py * scale + 0.5 };
                if (std::none_of(ideal.begin(), ideal.end(), [&](const Polygon& poly) { return Inside(poly, sample); }))
                    continue;
                if (std::any_of(outline.begin(), outline.end(), [&](const auto& edge) {
                        return DistanceToSegment(sample, edge.first, edge.second) <= kTolerancePx * scale;
                    }))
                    continue;
                if (canvas[(py + kCanvasHalf) * kCanvasSize + px + kCanvasHalf] == Drawing::PaletteIndex::transparent)
                    gaps.push_back({ px, py });
            }
        }
        return gaps;
    }
} // namespace

// The pieces of a cliff meet with no seam at every zoom level: a gap shows whatever was drawn there before.
TEST_F(ZooBaseGraphics, CliffFacesMeetTheSurfaceAndTheGround)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));

    for (int8_t level = 0; level <= 3; level++)
    {
        const auto gaps = CliffGaps(ZoomLevel{ level });
        std::string listed;
        for (size_t i = 0; i < gaps.size() && i < 24; i++)
            listed += "(" + std::to_string(gaps[i].x) + ", " + std::to_string(gaps[i].y) + ") ";
        EXPECT_TRUE(gaps.empty()) << "zoom " << static_cast<int>(level) << ": " << gaps.size()
                                  << " gap pixels (canvas coordinates, tile origin at 0,0): " << listed;
    }
}

TEST_F(ZooBaseGraphics, MissingOpenSetLeavesTheBlankStub)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath() + "-does-not-exist");
    ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));

    EXPECT_FALSE(IsFilled(GfxGetG1Element(static_cast<ImageIndex>(kGrassLaterEntries))));
    EXPECT_EQ(FindObjDataImage("TARMAC.DAT", 0), nullptr);
    // The stub still has the full element table.
    EXPECT_NE(GfxGetG1Element(static_cast<ImageIndex>(kHandymanLast)), nullptr);
}

namespace
{
    // A scratch copy of the generated set with a hand-written manifest, for malformed-input tests.
    class ScratchSet
    {
    public:
        explicit ScratchSet(const std::string& manifestJson)
            : _dir(std::filesystem::temp_directory_path() / ("zoo-g1-open-test-" + std::to_string(++_counter)))
        {
            std::filesystem::remove_all(_dir);
            std::filesystem::create_directories(_dir / "sheets");
            std::filesystem::copy_file(G1OpenPath() + "/sheets/peeps.png", _dir / "sheets" / "peeps.png");
            std::ofstream(_dir / "manifest.json") << manifestJson;
        }
        ~ScratchSet()
        {
            std::error_code ignored;
            std::filesystem::remove_all(_dir, ignored);
        }
        std::string path() const
        {
            return _dir.string();
        }

    private:
        static inline int _counter = 0;
        std::filesystem::path _dir;
    };

    // peeps.png is 1024 wide and about 19 tall; every manifest below slots one sprite at g1[10].
    std::string ManifestWith(const std::string& sprite, const std::string& g1 = R"([{"start":10,"sprites":["s"]}])")
    {
        return R"({"sprites":{"s":)" + sprite + R"(},"g1":)" + g1 + "}";
    }
    std::string Sprite(const std::string& fields)
    {
        return R"({"sheet":"sheets/peeps.png","x":0,"y":0,)" + fields + "}";
    }
    const std::string kGoodRect = R"("srcX":0,"srcY":0,"srcWidth":8,"srcHeight":17)";

    struct MalformedManifest
    {
        const char* name;
        std::string manifest;
    };
    void PrintTo(const MalformedManifest& m, std::ostream* os)
    {
        *os << m.name;
    }
} // namespace

TEST_F(ZooBaseGraphics, AcceptsAWellFormedHandWrittenManifest)
{
    ScratchSet set(ManifestWith(Sprite(kGoodRect)));
    const auto graphics = LoadOpenBaseGraphics(set.path());
    ASSERT_EQ(graphics.g1.count(10), 1u);
    EXPECT_EQ(graphics.g1.at(10).width, 8);
    EXPECT_EQ(graphics.g1.at(10).height, 17);
}

// M15 review (b): a fonts section built for another sprite-font layout (glyphCount differs from the engine's
// SPR_FONTS_GLYPH_COUNT) would put every glyph in the wrong slot. The set still loads, but with no font: every language
// falls back to TrueType.
TEST_F(ZooBaseGraphics, AFontSectionForAnotherGlyphCountFallsBackToTrueType)
{
    const auto fonts = [](uint32_t glyphCount) {
        return R"({"sprites":{"s":)" + Sprite(kGoodRect) + R"(},"g1":[{"start":10,"sprites":["s"]}],)"
            + R"("fonts":{"glyphCount":)" + std::to_string(glyphCount)
            + R"(,"ranges":[{"start":0,"sprites":["s"]}],"languages":["en-GB"]}})";
    };
    {
        ScratchSet set(fonts(SPR_FONTS_GLYPH_COUNT));
        const auto graphics = LoadOpenBaseGraphics(set.path());
        EXPECT_EQ(graphics.fonts.size(), 1u);
        EXPECT_EQ(graphics.fontLanguages, std::vector<std::string>{ "en-GB" });
    }
    for (const uint32_t other : { SPR_FONTS_GLYPH_COUNT - 1u, SPR_FONTS_GLYPH_COUNT + 1u })
    {
        ScratchSet set(fonts(other));
        const auto graphics = LoadOpenBaseGraphics(set.path());
        EXPECT_EQ(graphics.g1.count(10), 1u) << other << ": the rest of the set still loads";
        EXPECT_TRUE(graphics.fonts.empty()) << other;
        EXPECT_TRUE(graphics.fontLanguages.empty()) << other;
    }
}

class ZooBaseGraphicsMalformed : public ZooBaseGraphics, public ::testing::WithParamInterface<MalformedManifest>
{
};

TEST_P(ZooBaseGraphicsMalformed, IsRejectedWithoutTouchingMemoryOutsideTheSheet)
{
    ScratchSet set(GetParam().manifest);
    EXPECT_THROW(LoadOpenBaseGraphics(set.path()), std::runtime_error);

    // The engine-facing path degrades to the blank stub instead of failing.
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, set.path());
    ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));
    EXPECT_FALSE(IsFilled(GfxGetG1Element(static_cast<ImageIndex>(10))));
    EXPECT_EQ(FindObjDataImage("TARMAC.DAT", 0), nullptr);
}

INSTANTIATE_TEST_SUITE_P(
    ZooBaseGraphics, ZooBaseGraphicsMalformed,
    ::testing::Values(
        MalformedManifest{ "RectPastTheRightEdge", ManifestWith(Sprite(R"("srcX":1000,"srcY":0,"srcWidth":100,"srcHeight":10)")) },
        MalformedManifest{ "RectPastTheBottomEdge", ManifestWith(Sprite(R"("srcX":0,"srcY":10,"srcWidth":8,"srcHeight":200)")) },
        MalformedManifest{ "OriginBeyondTheSheet", ManifestWith(Sprite(R"("srcX":3000,"srcY":0,"srcWidth":1,"srcHeight":1)")) },
        MalformedManifest{ "NegativeOffset", ManifestWith(Sprite(R"("srcX":-4,"srcY":0,"srcWidth":8,"srcHeight":8)")) },
        MalformedManifest{ "NegativeSize", ManifestWith(Sprite(R"("srcX":0,"srcY":0,"srcWidth":-8,"srcHeight":8)")) },
        MalformedManifest{ "ZoomOffsetNonZero", ManifestWith(Sprite(kGoodRect + R"(,"zoom":5)")) },
        MalformedManifest{ "KeepPaletteOnAnRgbaSheet", ManifestWith(Sprite(kGoodRect + R"(,"palette":"keep")")) },
        MalformedManifest{ "UnknownSpriteId", ManifestWith(Sprite(kGoodRect), R"([{"start":10,"sprites":["nope"]}])") },
        MalformedManifest{
            "SheetPathWithDotDot", R"({"sprites":{"s":{"sheet":"../x.png","x":0,"y":0}},"g1":[{"start":10,"sprites":["s"]}]})" },
        MalformedManifest{
            "AbsoluteSheetPath", R"({"sprites":{"s":{"sheet":"/etc/hosts","x":0,"y":0}},"g1":[{"start":10,"sprites":["s"]}]})" },
        MalformedManifest{ "MissingG1", R"({"sprites":{}})" },
        MalformedManifest{ "MissingSprites", R"({"g1":[]})" },
        MalformedManifest{
            "NegativeRangeStart", ManifestWith(Sprite(kGoodRect), R"([{"start":-3,"sprites":["s"]}])") },
        MalformedManifest{
            "NonIntegerRangeStart", ManifestWith(Sprite(kGoodRect), R"([{"start":"ten","sprites":["s"]}])") },
        MalformedManifest{ "NotJson", "this is not json" }),
    [](const ::testing::TestParamInfo<MalformedManifest>& info) { return std::string(info.param.name); });
