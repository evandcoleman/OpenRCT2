// ZOO_NO_RCT2 base graphics: the g1 entries and ObjData images a minimal park draws must be filled by the
// open set, anchored where the paint code puts them (Paint.Surface.cpp, Paint.Path.cpp, Paint.Staff.cpp).
// Expectations are computed here from the engine's projection, not read back from the generator.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <cmath>
#include <cstdlib>
#include <openrct2/Context.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/zoo/BaseGraphics.h>
#include <openrct2/zoo/ZooRuntime.h>
#include <string>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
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
        EXPECT_NEAR(e.xOffset, expected.x0, 1.5);
        EXPECT_NEAR(e.yOffset, expected.y0, 1.5);
        EXPECT_NEAR(e.xOffset + e.width, expected.x1, 1.5);
        EXPECT_NEAR(e.yOffset + e.height, expected.y1, 1.5);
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
        EXPECT_NEAR(peep->xOffset + peep->width / 2.0, 0, 1.5) << "g1[" << index << "] centred";
        EXPECT_GE(peep->height, 12);
        EXPECT_LE(peep->height, 24);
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
