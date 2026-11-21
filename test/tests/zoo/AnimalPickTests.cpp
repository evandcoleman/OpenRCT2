/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3580: what an info click resolves to when an animal and a person overlap on screen.
//
// Upstream picks the last-drawn sprite whose own pixel is under the cursor, so a guest drawn in front of an animal hides
// it, and a click that lands beside a small animal finds nothing under the cursor (the UI then falls back to the nearest
// guest). The tests ask the real hit test (GetMapCoordinatesFromRenderTarget, the code under the window lookup) for the
// entity at screen points and compare with what upstream's own pixel test says there:
//   - where the guest hides the animal's pixels, the click resolves to the animal;
//   - where the cursor is on the guest only, it still resolves to the guest;
//   - a small animal is picked a few pixels beyond its sprite, even with a guest beside it, and not far from it;
//   - a park with no animals resolves exactly as upstream does.
// The animal's sprite rectangle comes from the paint session (the sprite the viewport draws, not a re-derivation).

#include "ZooAnimalFixture.h"

#include "ZooTestData.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <limits>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/actions/GameActionResult.h>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/G1Element.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/interface/ViewportHitTest.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/opendata/BaseGraphics.h>
#include <openrct2/opendata/OpenDataRuntime.h>
#include <openrct2/paint/Paint.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/entity/Animal.h>
#include <optional>
#include <set>
#include <utility>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;
using namespace OpenRCT2::Drawing;

namespace
{
    constexpr std::string_view kMeerkatObjectId = "zoo.animal.meerkat";
    constexpr TileCoordsXY kCapybaraTile{ 5, 5 };
    constexpr TileCoordsXY kMeerkatTile{ 6, 6 };
    // How far in front of the animal (straight down the screen, in map units along the diagonal) the guest stands.
    constexpr int32_t kGuestInFront = 14;
    // The pick margin around a small animal's sprite (D-3581): a click up to this close is the animal's.
    constexpr int32_t kMarginPx = 4;
    // Inside the margin, with a pixel to spare.
    constexpr int32_t kNearPx = 3;
    // A click this far from a small animal's sprite is not the animal's.
    constexpr int32_t kFarPx = 14;
    constexpr int32_t kScanStep = 2;
    const ViewportInteractionItems kClickFilter{ ViewportInteractionItem::entity, ViewportInteractionItem::ride,
                                                 ViewportInteractionItem::parkEntrance };

    struct Rect
    {
        int32_t left, top, right, bottom; // right and bottom exclusive
        [[nodiscard]] bool contains(const ScreenCoordsXY& p) const
        {
            return p.x >= left && p.x < right && p.y >= top && p.y < bottom;
        }
        // Chebyshev distance from the point to the rectangle (0 inside).
        [[nodiscard]] int32_t distanceTo(const ScreenCoordsXY& p) const
        {
            const auto dx = std::max({ left - p.x, 0, p.x - (right - 1) });
            const auto dy = std::max({ top - p.y, 0, p.y - (bottom - 1) });
            return std::max(dx, dy);
        }
    };
} // namespace

class ZooAnimalPick : public ZooAnimalFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kCapybaraObjectId) == nullptr
            || context->GetObjectRepository().FindObject(kMeerkatObjectId) == nullptr)
            GTEST_SKIP() << "the zoo objects are not installed (ninja -C build install)";
        // Graphics on, with the open base set loaded (it holds the guests' walking frames), so the sprites have real
        // pixels to hit-test.
        gOpenRCT2NoGraphics = false;
        setenv(OpenData::kEnvNoRCT2, "1", 1);
        setenv(OpenData::kEnvG1OpenPath, G1OpenPath().c_str(), 1);
        ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));
        context->GetObjectManager().UnloadAll();
        seed();
    }
    void TearDown() override
    {
        GfxUnloadG1();
        unsetenv(OpenData::kEnvNoRCT2);
        unsetenv(OpenData::kEnvG1OpenPath);
        gOpenRCT2NoGraphics = true;
        ZooTestFixture::TearDown();
    }

    uint8_t rotation = 0;
    EntityId capybaraId = EntityId::GetNull();
    EntityId meerkatId = EntityId::GetNull();
    EntityId guestId = EntityId::GetNull();

    void buildScene(bool withMeerkat)
    {
        buildPark();
        ASSERT_FALSE(HasFatalFailure());
        const auto home = encloseAround(kCapybaraTile);
        ASSERT_FALSE(home.IsNull());
        auto* capy = spawnAnimal(kCapybaraTile, home);
        ASSERT_NE(capy, nullptr);
        capybaraId = capy->id;
        if (withMeerkat)
        {
            const auto meerkat = loadSpeciesObject(kMeerkatObjectId);
            ASSERT_NE(meerkat, kObjectEntryIndexNull);
            auto* animal = spawnAnimal(kMeerkatTile, home, meerkat);
            ASSERT_NE(animal, nullptr);
            meerkatId = animal->id;
        }
        gameState().entities.updateEntitiesSpatialIndex();
    }

    Animal& animalById(EntityId id)
    {
        return *gameState().entities.getEntity<Animal>(id);
    }

    // A guest standing `d` map units toward the camera from `from`, the diagonal that is straight down the screen.
    void placeGuestInFront(const CoordsXYZ& from, int32_t d)
    {
        placeGuestInFront(from, d, guestId);
    }

    void placeGuestInFront(const CoordsXYZ& from, int32_t d, EntityId& slot)
    {
        std::optional<CoordsXYZ> best;
        int32_t bestScore = std::numeric_limits<int32_t>::min();
        for (const auto& [sx, sy] : { std::pair{ 1, 1 }, std::pair{ -1, 1 }, std::pair{ -1, -1 }, std::pair{ 1, -1 } })
        {
            const CoordsXYZ at{ from.x + sx * d, from.y + sy * d, from.z };
            const auto here = Translate3DTo2DWithZ(rotation, from);
            const auto there = Translate3DTo2DWithZ(rotation, at);
            const auto score = (there.y - here.y) * 4 - std::abs(there.x - here.x) * 4;
            if (score > bestScore)
            {
                bestScore = score;
                best = at;
            }
        }
        ASSERT_TRUE(best.has_value());
        auto* guest = gameState().entities.tryGetEntity<Guest>(slot);
        if (guest == nullptr)
        {
            guest = Guest::generate(*best);
            ASSERT_NE(guest, nullptr);
            guest->outsideOfPark = false;
            ASSERT_EQ(guest->place(TileCoordsXYZ(*best), true).error, GameActions::Status::ok);
            slot = guest->id;
        }
        guest->moveTo(*best);
        gameState().entities.updateEntitiesSpatialIndex();
    }

    void parkGuestAway()
    {
        if (auto* guest = gameState().entities.tryGetEntity<Guest>(guestId))
        {
            guest->moveTo(tileCentre({ 12, 12 }));
            gameState().entities.updateEntitiesSpatialIndex();
        }
    }

    static RenderTarget cursorTarget(const ScreenCoordsXY& p)
    {
        RenderTarget rt;
        rt.x = p.x;
        rt.y = p.y;
        rt.width = 1;
        rt.height = 1;
        rt.zoom_level = ZoomLevel{ 0 };
        rt.cullingX = p.x;
        rt.cullingY = p.y;
        rt.cullingWidth = 1;
        rt.cullingHeight = 1;
        return rt;
    }

    // Upstream's answer: the paint session's own last-drawn-pixel pick, with none of the zoo's preference.
    InteractionInfo upstreamAt(const ScreenCoordsXY& p)
    {
        auto rt = cursorTarget(p);
        auto* session = PaintSessionAlloc(rt, ViewportFlags{}, rotation);
        PaintSessionGenerate(*session);
        PaintSessionArrange(*session);
        const auto info = SetInteractionInfoFromPaintSession(session, ViewportFlags{}, kClickFilter);
        PaintSessionFree(session);
        return info;
    }

    // The entity a click at `p` resolves to, as the viewport resolves it.
    EntityBase* clickAt(const ScreenCoordsXY& p)
    {
        auto rt = cursorTarget(p);
        const auto info = GetMapCoordinatesFromRenderTarget(rt, ViewportFlags{}, rotation, kClickFilter);
        return info.interactionType == ViewportInteractionItem::entity ? info.Entity : nullptr;
    }

    static bool is(const EntityBase* entity, EntityId id)
    {
        return entity != nullptr && entity->id == id;
    }

    // The sprite rectangle the viewport draws for `id` (zoom 0), from a paint session over a window around it.
    std::optional<Rect> drawnRect(EntityId id)
    {
        const auto* entity = gameState().entities.getEntity(id);
        if (entity == nullptr)
            return std::nullopt;
        const auto centre = Translate3DTo2DWithZ(rotation, entity->getLocation());
        RenderTarget rt = cursorTarget({ centre.x - 64, centre.y - 64 });
        rt.width = rt.cullingWidth = 128;
        rt.height = rt.cullingHeight = 128;
        auto* session = PaintSessionAlloc(rt, ViewportFlags{}, rotation);
        PaintSessionGenerate(*session);
        PaintSessionArrange(*session);
        std::optional<Rect> found;
        for (const PaintStruct* ps = session->PaintHead; ps != nullptr; ps = ps->NextQuadrantEntry)
        {
            for (const PaintStruct* part = ps; part != nullptr; part = part->Children)
            {
                if (part->InteractionItem != ViewportInteractionItem::entity || part->Entity == nullptr
                    || part->Entity->id != id)
                    continue;
                const auto* g1 = GfxGetG1Element(part->image_id);
                if (g1 == nullptr || g1->width <= 0)
                    continue;
                const auto left = part->ScreenPos.x + g1->xOffset;
                const auto top = part->ScreenPos.y + g1->yOffset;
                const Rect rect{ left, top, left + g1->width, top + g1->height };
                // the body, not the flier's shadow: the larger sprite
                if (!found || (rect.right - rect.left) * (rect.bottom - rect.top)
                        > (found->right - found->left) * (found->bottom - found->top))
                    found = rect;
            }
        }
        PaintSessionFree(session);
        return found;
    }

    // The points of `area` (step kScanStep) where upstream resolves to `id`.
    std::vector<ScreenCoordsXY> upstreamHits(const Rect& area, EntityId id)
    {
        std::vector<ScreenCoordsXY> hits;
        for (auto y = area.top; y < area.bottom; y += kScanStep)
            for (auto x = area.left; x < area.right; x += kScanStep)
            {
                const auto info = upstreamAt({ x, y });
                if (info.interactionType == ViewportInteractionItem::entity && info.Entity != nullptr && info.Entity->id == id)
                    hits.push_back({ x, y });
            }
        return hits;
    }

    // `area` grown by `margin` on every side.
    static Rect grown(const Rect& r, int32_t margin)
    {
        return { r.left - margin, r.top - margin, r.right + margin, r.bottom + margin };
    }
};

// A guest standing in front of a capybara hides part of it from upstream's pick. Wherever the guest hides the animal's
// own pixels, the click is the animal's; wherever only the guest's pixels are under the cursor, it is still the guest's.
// Checked in all four view rotations, in one scene so it is built once.
TEST_F(ZooAnimalPick, AnAnimalBehindAGuestIsStillTheAnimalWhereItsPixelsAre)
{
    buildScene(false);
    ASSERT_FALSE(HasFatalFailure());
    for (uint8_t view = 0; view < 4; view++)
    {
        SCOPED_TRACE(testing::Message() << "view rotation " << int(view));
        rotation = view;
        const auto capybaraRect = drawnRect(capybaraId);
        ASSERT_TRUE(capybaraRect.has_value()) << "the capybara paints no sprite";

        // The animal's own pixels: where upstream resolves to it with nobody else about (the guest, if there, is moved
        // to the far corner of the pen).
        parkGuestAway();
        const auto animalPixels = upstreamHits(*capybaraRect, capybaraId);
        ASSERT_GT(animalPixels.size(), 8u) << "the capybara's sprite has too few opaque pixels to test with";

        placeGuestInFront(animalById(capybaraId).getLocation(), kGuestInFront);
        ASSERT_FALSE(HasFatalFailure());

        // Precondition (the bug): upstream gives some of the animal's pixels to the guest.
        std::vector<ScreenCoordsXY> hidden;
        for (const auto& p : animalPixels)
        {
            const auto info = upstreamAt(p);
            if (info.interactionType == ViewportInteractionItem::entity && info.Entity != nullptr
                && info.Entity->id == guestId)
                hidden.push_back(p);
        }
        ASSERT_FALSE(hidden.empty()) << "the guest hides none of the capybara: the scene does not overlap";

        for (const auto& p : hidden)
            EXPECT_TRUE(is(clickAt(p), capybaraId)) << "click at " << p.x << "," << p.y << " is not the capybara";

        // The guest's own pixels, off the animal and its margin: still the guest.
        const auto guestRect = drawnRect(guestId);
        ASSERT_TRUE(guestRect.has_value());
        size_t guestOnly = 0;
        for (const auto& p : upstreamHits(*guestRect, guestId))
        {
            if (grown(*capybaraRect, kMarginPx).contains(p))
                continue;
            guestOnly++;
            EXPECT_TRUE(is(clickAt(p), guestId)) << "click at " << p.x << "," << p.y << " is not the guest";
        }
        EXPECT_GT(guestOnly, 0u) << "no guest-only pixel outside the capybara's pick area to test";
    }
}

// A meerkat is a few pixels across. A click a little beside it is the meerkat's, a click far from it is not.
TEST_F(ZooAnimalPick, ASmallAnimalIsPickedJustBesideItsSprite)
{
    buildScene(true);
    ASSERT_FALSE(HasFatalFailure());
    const auto meerkatRect = drawnRect(meerkatId);
    ASSERT_TRUE(meerkatRect.has_value());
    ASSERT_LE(std::max(meerkatRect->right - meerkatRect->left, meerkatRect->bottom - meerkatRect->top), 24)
        << "the meerkat is no longer a small sprite: revisit kSmallAnimalSpan";

    // Keep to the points away from the capybara, so the ring is the meerkat's alone.
    const auto capybaraRect = drawnRect(capybaraId);
    ASSERT_TRUE(capybaraRect.has_value());
    size_t near = 0;
    size_t far = 0;
    const auto scan = grown(*meerkatRect, kFarPx + 2);
    for (auto y = scan.top; y < scan.bottom; y += kScanStep)
        for (auto x = scan.left; x < scan.right; x += kScanStep)
        {
            const ScreenCoordsXY p{ x, y };
            if (grown(*capybaraRect, kFarPx + 2).contains(p))
                continue;
            const auto distance = meerkatRect->distanceTo(p);
            if (distance <= kNearPx)
            {
                near++;
                EXPECT_TRUE(is(clickAt(p), meerkatId)) << "click " << distance << "px from the meerkat at " << x << "," << y;
            }
            else if (distance >= kFarPx)
            {
                far++;
                EXPECT_FALSE(is(clickAt(p), meerkatId)) << "click " << distance << "px from the meerkat at " << x << "," << y;
            }
        }
    EXPECT_GT(near, 0u);
    EXPECT_GT(far, 0u);
}

// A guest beside a small animal does not take the click from the strip around the animal.
TEST_F(ZooAnimalPick, AGuestBesideASmallAnimalDoesNotTakeTheClickNextToIt)
{
    buildScene(true);
    ASSERT_FALSE(HasFatalFailure());
    placeGuestInFront(animalById(meerkatId).getLocation(), kGuestInFront);
    ASSERT_FALSE(HasFatalFailure());
    const auto meerkatRect = drawnRect(meerkatId);
    ASSERT_TRUE(meerkatRect.has_value());
    const auto capybaraRect = drawnRect(capybaraId);
    ASSERT_TRUE(capybaraRect.has_value());

    // Points in the strip beside the meerkat where upstream gives the click to the guest.
    size_t takenByGuest = 0;
    const auto scan = grown(*meerkatRect, kNearPx);
    for (auto y = scan.top; y < scan.bottom; y++)
        for (auto x = scan.left; x < scan.right; x++)
        {
            const ScreenCoordsXY p{ x, y };
            if (grown(*capybaraRect, kMarginPx).contains(p))
                continue;
            const auto info = upstreamAt(p);
            if (info.interactionType != ViewportInteractionItem::entity || info.Entity == nullptr
                || info.Entity->id != guestId)
                continue;
            takenByGuest++;
            EXPECT_TRUE(is(clickAt(p), meerkatId)) << "click at " << x << "," << y << " is not the meerkat";
        }
    EXPECT_GT(takenByGuest, 0u) << "the guest takes no click from the strip beside the meerkat: the scene does not overlap";
}

// With no animal in the park the pick is upstream's, point for point.
TEST_F(ZooAnimalPick, AParkWithNoAnimalsResolvesAsUpstreamDoes)
{
    buildScene(false);
    ASSERT_FALSE(HasFatalFailure());
    const auto rect = drawnRect(capybaraId);
    ASSERT_TRUE(rect.has_value());
    placeGuestInFront(animalById(capybaraId).getLocation(), kGuestInFront);
    ASSERT_FALSE(HasFatalFailure());
    animalById(capybaraId).remove(gameState());
    gameState().entities.updateEntitiesSpatialIndex();

    const auto area = grown(*rect, 8);
    size_t guestHits = 0;
    for (auto y = area.top; y < area.bottom; y += kScanStep)
        for (auto x = area.left; x < area.right; x += kScanStep)
        {
            const auto upstream = upstreamAt({ x, y });
            const auto* resolved = clickAt({ x, y });
            const EntityBase* expected = upstream.interactionType == ViewportInteractionItem::entity ? upstream.Entity : nullptr;
            EXPECT_EQ(resolved, expected) << "at " << x << "," << y;
            guestHits += expected != nullptr;
        }
    EXPECT_GT(guestHits, 0u) << "the guest paints no pixel to compare";
}

// Capture helper, not a check: with ZOO_PICK_CAPTURE=<dir> it saves, for view rotations 0 and 3, the pen with a guest in
// front of a capybara and another beside a meerkat (pick-r<rotation>.park), and the click points a viewer would try, in
// the pixels of the capture (pick-r<rotation>.json, with the `openrct2-cli screenshot` arguments), for
// tools/zoo-art/mark_pick_points.py. Skipped otherwise.
TEST_F(ZooAnimalPick, WritesThePickCapture)
{
    const char* dir = std::getenv("ZOO_PICK_CAPTURE");
    if (dir == nullptr)
        GTEST_SKIP() << "set ZOO_PICK_CAPTURE to write the pick capture";
    constexpr int32_t kWidth = 160;
    constexpr int32_t kHeight = 112;
    buildScene(false);
    ASSERT_FALSE(HasFatalFailure());
    const auto meerkatSpecies = loadSpeciesObject(kMeerkatObjectId);
    ASSERT_NE(meerkatSpecies, kObjectEntryIndexNull);
    const auto home = encloseAround(kCapybaraTile);
    auto* meerkat = spawnAnimal({ 7, 7 }, home, meerkatSpecies);
    ASSERT_NE(meerkat, nullptr);
    meerkatId = meerkat->id;
    EntityId capybaraGuest = EntityId::GetNull();
    EntityId meerkatGuest = EntityId::GetNull();
    const auto centre = CoordsXYZ{ (animalById(capybaraId).x + meerkat->x) / 2, (animalById(capybaraId).y + meerkat->y) / 2,
                                   animalById(capybaraId).z };

    for (const uint8_t view : { uint8_t{ 0 }, uint8_t{ 3 } })
    {
        rotation = view;
        placeGuestInFront(animalById(capybaraId).getLocation(), kGuestInFront, capybaraGuest);
        // in front of the meerkat too: its sprite is so small the guest's pixels reach into the margin around it
        placeGuestInFront(animalById(meerkatId).getLocation(), kGuestInFront, meerkatGuest);
        gameState().entities.updateEntitiesSpatialIndex();

        const auto origin = Translate3DTo2DWithZ(view, centre) - ScreenCoordsXY{ kWidth / 2, kHeight / 2 };
        const auto path = std::string(dir) + "/pick-r" + std::to_string(view);
        {
            ParkFileExporter exporter;
            FileStream stream(path + ".park", FileMode::write);
            exporter.Export(gameState(), stream, kParkFileSaveCompressionLevel);
        }
        std::string points;
        auto emit = [&](const ScreenCoordsXY& p, const char* cls, const char* resolved) {
            points += std::string(points.empty() ? "" : ",") + "{\"x\":" + std::to_string(p.x - origin.x) + ",\"y\":"
                + std::to_string(p.y - origin.y) + ",\"class\":\"" + cls + "\",\"resolved\":\"" + resolved + "\"}";
        };
        auto name = [&](const ScreenCoordsXY& p) {
            const auto* hit = clickAt(p);
            if (hit == nullptr)
                return "none";
            return hit->id == capybaraId ? "capybara" : hit->id == meerkatId ? "meerkat" : "guest";
        };
        // a grid over each animal and the guest in front of it: what a click there resolves to
        for (const auto id : { capybaraId, meerkatId })
        {
            const auto rect = drawnRect(id);
            ASSERT_TRUE(rect.has_value());
            const auto area = grown(*rect, kFarPx);
            for (auto y = area.top; y < area.bottom + 14; y += 3)
                for (auto x = area.left; x < area.right; x += 3)
                {
                    const ScreenCoordsXY p{ x, y };
                    const auto resolved = name(p);
                    const auto upstream = upstreamAt(p);
                    const bool upstreamNone = upstream.interactionType != ViewportInteractionItem::entity;
                    const char* cls = std::string(resolved) == "guest" ? "guest" : "animal";
                    if (std::string(resolved) == "none" && upstreamNone)
                        continue;
                    emit(p, cls, resolved);
                }
        }
        std::FILE* json = std::fopen((path + ".json").c_str(), "w");
        ASSERT_NE(json, nullptr);
        std::fprintf(
            json, "{\"args\":\"%d %d %d %d %d 0 %d\",\"points\":[%s]}\n", kWidth, kHeight, centre.x, centre.y, centre.z,
            int(view), points.c_str());
        std::fclose(json);
    }
}
