/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3623: a tall animal's sort box reaches its sprite's top, so the sort cannot draw the head under anything that is
// really behind the animal.
//
// The sort (Paint.cpp CheckBoundingBox) puts a struct that sorts later behind the one being visited only when the
// visited box's top (z_end) reaches the other's base. A fixed 16-high box therefore leaves a back-of-pen fence, or a guest
// on a path above the pen, "above" a 32 or 64 high animal: it is drawn after the animal and clips its head. These tests
// run the real sort over the real box functions, with the wall and guest boxes the wall and guest painters give, and
// place everything from the footprint tile and the terrain height at it.

#include "ZooAnimalFixture.h"
#include "ZooTestData.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/opendata/BaseGraphics.h>
#include <openrct2/opendata/OpenDataRuntime.h>
#include <openrct2/paint/Paint.h>
#include <openrct2/paint/entity/Paint.Peep.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/paint/Paint.Animal.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;
using namespace OpenRCT2::Drawing;

namespace
{
    // The smallest sort box (the sprite top of every species before D-3623 fits under it).
    constexpr int32_t kTallStandingHeight = 64;
    // Where a synthetic tall sprite's top is, in screen pixels above the anchor: z units are pixels at zoom 0.
    constexpr double kTallSpriteTopPx = 60.0;

    constexpr int32_t kLandStepZ = 2 * kCoordsZStep; // one step of land height

    // A steel fence (zoo.wall.fence_steel, height 3 units of 8): Paint.Wall.cpp gives a flat wall of height n a box
    // 8n-2 high starting 1 above its base, 1 unit thick, 1 unit in from its edge on its own tile (30 on the next).
    constexpr int32_t kFenceHeight = 3;

    // A synthetic species of the given standing height.
    AnimalSpecies SpeciesOfHeight(int32_t standingHeight)
    {
        AnimalSpecies species;
        species.standingHeight = standingHeight;
        return species;
    }

    struct EdgeFence
    {
        CoordsXYZ offset;
        BoundBoxXYZ box;
    };

    // The wall painter's box for a flat wall of view direction `d` (the wall's direction plus the view rotation; at rotation
    // 0, edge 0 is the low x edge, 1 high y, 2 high x, 3 low y) at base z. PaintAddImageAsParent turns it into the world.
    EdgeFence FenceOnEdge(Direction d, int32_t z)
    {
        constexpr int32_t bbHeight = kFenceHeight * 8 - 2;
        switch (d)
        {
            case 0:
                return { { 0, 0, z }, { { 1, 1, z + 1 }, { 1, 28, bbHeight } } };
            case 1:
                return { { 1, 31, z }, { { 2, 30, z + 1 }, { 29, 1, bbHeight } } };
            case 2:
                return { { 31, 0, z }, { { 30, 2, z + 1 }, { 1, 29, bbHeight } } };
            default:
                return { { 2, 1, z }, { { 1, 1, z + 1 }, { 28, 1, bbHeight } } };
        }
    }

    // Where the tile painter puts a tile's sprite position (Paint.TileElement.cpp): the corner of the tile nearest the
    // view's origin, from which the painters' view-frame offsets are rotated into the world.
    CoordsXY TileSpritePosition(const TileCoordsXY& tile, uint8_t rotation)
    {
        auto at = tile.toCoordsXY();
        if (rotation == 1 || rotation == 2)
            at.x += kCoordsXYStep;
        if (rotation == 2 || rotation == 3)
            at.y += kCoordsXYStep;
        return at;
    }

    // The tile step across edge `d`.
    TileCoordsXY StepAcross(Direction d)
    {
        constexpr std::array<TileCoordsXY, 4> kSteps = { TileCoordsXY{ -1, 0 }, TileCoordsXY{ 0, 1 }, TileCoordsXY{ 1, 0 },
                                                         TileCoordsXY{ 0, -1 } };
        return kSteps[d];
    }

    constexpr std::array<CoordsXY, 4> kEdgeMidpoints = { CoordsXY{ -16, 0 }, CoordsXY{ 0, 16 }, CoordsXY{ 16, 0 },
                                                         CoordsXY{ 0, -16 } };

    // Whether a point `offset` from the tile centre is nearer the viewer than the centre at `rotation`.
    int32_t ScreenDepth(uint8_t rotation, const CoordsXY& offset)
    {
        return Translate3DTo2DWithZ(rotation, CoordsXYZ{ offset, 0 }).y;
    }

    struct SortedItem
    {
        enum class Side
        {
            behind,
            animal,
            inFront
        };
        Side side;
        std::string name;
        CoordsXY spritePosition;
        CoordsXYZ offset;
        BoundBoxXYZ box;
    };

    // The images the paint structs are drawn in, by item index, in draw order.
    std::vector<size_t> DrawOrder(const std::vector<SortedItem>& items, const std::vector<size_t>& insertion, uint8_t rotation)
    {
        RenderTarget rt;
        rt.x = -4096;
        rt.y = -4096;
        rt.width = rt.cullingWidth = 8192;
        rt.height = rt.cullingHeight = 8192;
        rt.cullingX = -4096;
        rt.cullingY = -4096;
        rt.zoom_level = ZoomLevel{ 0 };
        auto* session = PaintSessionAlloc(rt, ViewportFlags{}, rotation);
        constexpr uint32_t kFirstImage = 6409; // a guest frame of the open base set
        for (const auto index : insertion)
        {
            const auto& item = items[index];
            session->SpritePosition = item.spritePosition;
            PaintAddImageAsParent(*session, ImageId(kFirstImage + static_cast<uint32_t>(index)), item.offset, item.box);
        }
        PaintSessionArrange(*session);
        std::vector<size_t> order;
        for (const PaintStruct* ps = session->PaintHead; ps != nullptr; ps = ps->NextQuadrantEntry)
            order.push_back(ps->image_id.GetIndex() - kFirstImage);
        PaintSessionFree(session);
        return order;
    }
} // namespace

class ZooAnimalPaint : public ZooAnimalFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        // Graphics on, with the open base set loaded: the sort needs sprite elements to place structs.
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

    // Runs the real sort over `species`' own box (its footprint tile and the terrain height there) among fences and a guest.
    void ExpectSortsBetweenFences(const AnimalSpecies& species);
};

// The sort box never ends below the top of any sprite the species draws (opaque top, from the model geometry).
TEST_F(ZooAnimalPaint, SortBoxCoversSpriteTop)
{
    const auto spriteTop = [](const json_t& truth) {
        double top = 0;
        for (const auto& image : truth.at("images"))
            top = std::max(top, -image.at("bbox")[1].get<double>());
        return top;
    };

    // a species whose data says it stands 64 high, drawn 60 px tall
    const auto tall = SpeciesOfHeight(kTallStandingHeight);
    EXPECT_GE(AnimalBoundBox(tall, 0, false).length.z, kTallSpriteTopPx) << "a synthetic tall species";

    for (const auto id : kSpeciesObjectIds)
    {
        SCOPED_TRACE(std::string(id));
        const auto truth = Json::ReadFromFile(SpriteTruthPath(id));
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), true);
        ASSERT_NE(object, nullptr);
        const auto& species = static_cast<AnimalObject&>(*object).getSpecies();
        EXPECT_GE(AnimalBoundBox(species, 0, false).length.z, spriteTop(truth))
            << "the sprite reaches above the box that sorts it";
        EXPECT_GE(AnimalBoundBox(species, 0, true).length.z, spriteTop(truth)) << "beside a support too";
    }
}

// A tall animal in a pen sorts after the fence behind it and anything behind that, and before the fence in front of it
// and a guest on the next tile, in every view, whichever order the paint calls arrive in, whatever the ground does under
// the neighbours: a guest on a path above the pen is behind the animal, not above it.
void ZooAnimalPaint::ExpectSortsBetweenFences(const AnimalSpecies& species)
{
    constexpr TileCoordsXY kTile{ 8, 8 }; // the animal's footprint tile
    const auto ground = tileCentre(kTile); // the terrain height at the footprint tile
    const std::array<bool, 4> walled{ true, true, true, true };
    const auto box = ClearOfWalls(AnimalBoundBox(species, ground.z, false), ground, walled);

    // the guest's tile steps, and how far its ground is above or below the animal's
    constexpr std::array<int32_t, 3> kRises = { 0, 16, 32 };
    for (uint8_t rotation = 0; rotation < 4; rotation++)
    {
        const auto centre = ScreenDepth(rotation, { 0, 0 });
        for (const bool neighbourOwnsFence : { false, true })
        {
            for (int32_t dx = -1; dx <= 1; dx++)
            {
                for (int32_t dy = -1; dy <= 1; dy++)
                {
                    const auto depth = ScreenDepth(rotation, { dx * 32, dy * 32 });
                    if (depth == centre) // the tile itself and the two beside it on screen
                        continue;
                    for (const auto rise : kRises)
                    {
                        // A guest standing at or above the animal's sort-box top has its feet clear of the head, so no
                        // sort order can clip the head: only a guest whose feet are below the top can be drawn over it.
                        if (rise >= box.length.z)
                            continue;
                        SCOPED_TRACE(
                            "rotation " + std::to_string(rotation) + ", guest tile step " + std::to_string(dx) + "," + std::to_string(dy)
                            + ", rise " + std::to_string(rise) + (neighbourOwnsFence ? ", fences owned by the neighbours" : ""));
                        std::vector<SortedItem> items;
                        items.push_back({ SortedItem::Side::animal, "animal", CoordsXY{ ground.x, ground.y }, { 0, 0, ground.z }, { box.offset, box.length } });
                        for (Direction d = 0; d < 4; d++)
                        {
                            const bool inFront = ScreenDepth(rotation, kEdgeMidpoints[d]) > centre;
                            const auto side = inFront ? SortedItem::Side::inFront : SortedItem::Side::behind;
                            const auto owner = neighbourOwnsFence ? kTile + StepAcross(d) : kTile;
                            // the wall painter works in the view's frame: the wall's direction plus the rotation
                            const auto edge = static_cast<Direction>(((neighbourOwnsFence ? d + 2 : d) + rotation) & 3);
                            const auto fence = FenceOnEdge(edge, ground.z);
                            items.push_back({ side, "fence on edge " + std::to_string(d), TileSpritePosition(owner, rotation), fence.offset, fence.box });
                        }
                        const auto guestTile = kTile + TileCoordsXY{ dx, dy };
                        const auto guestAt = CoordsXYZ{ guestTile.toCoordsXY().toTileCentre(), ground.z + rise };
                        items.push_back({ depth > centre ? SortedItem::Side::inFront : SortedItem::Side::behind,
                                          "guest",
                                          CoordsXY{ guestAt.x, guestAt.y },
                                          kPaintPeepOffset(guestAt.z),
                                          kPaintPeepBoundBox(guestAt.z) });

                        std::vector<size_t> insertion(items.size());
                        std::iota(insertion.begin(), insertion.end(), size_t{ 0 });
                        size_t arrangement = 0;
                        do
                        {
                            // every 5th arrangement keeps the run short: 720 orders of six calls, sampled across all of them
                            if (arrangement++ % 5 != 0)
                                continue;
                            const auto order = DrawOrder(items, insertion, rotation);
                            ASSERT_EQ(order.size(), items.size());
                            std::vector<size_t> position(items.size());
                            for (size_t i = 0; i < order.size(); i++)
                                position[order[i]] = i;
                            for (size_t i = 1; i < items.size(); i++)
                            {
                                const bool after = position[i] > position[0];
                                if (items[i].side == SortedItem::Side::behind)
                                    EXPECT_FALSE(after) << items[i].name << " is behind the animal but is drawn over it";
                                else
                                    EXPECT_TRUE(after) << items[i].name << " is in front of the animal but is drawn under it";
                            }
                            if (HasFailure())
                                return;
                        } while (std::next_permutation(insertion.begin(), insertion.end()));
                    }
                }
            }
        }
    }
}

TEST_F(ZooAnimalPaint, TallAnimalSortsBetweenFrontAndBackFence)
{
    buildPark();
    ASSERT_FALSE(HasFatalFailure());
    ExpectSortsBetweenFences(SpeciesOfHeight(kTallStandingHeight));
}

// D-3623, I3: the same check on the real giraffe and elephant sprites rather than a synthetic height. Their opaque tops
// (sprite-truth) must fit the box that sorts them, and that box, set from their footprint tile and its terrain height,
// must sort between the fences and the guests so no head is drawn under a fence behind it.
TEST_F(ZooAnimalPaint, RealGiraffeAndElephantSortBetweenFrontAndBackFence)
{
    buildPark();
    ASSERT_FALSE(HasFatalFailure());
    for (const std::string_view id : { "zoo.animal.giraffe", "zoo.animal.elephant" })
    {
        SCOPED_TRACE(std::string(id));
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), true);
        ASSERT_NE(object, nullptr);
        const auto& species = static_cast<AnimalObject&>(*object).getSpecies();
        double spriteTop = 0;
        for (const auto& image : Json::ReadFromFile(SpriteTruthPath(id)).at("images"))
            spriteTop = std::max(spriteTop, -image.at("bbox")[1].get<double>());
        EXPECT_GE(AnimalBoundBox(species, 0, false).length.z, spriteTop) << "the head reaches above its sort box";
        ExpectSortsBetweenFences(species);
        if (HasFailure())
            return;
    }
}

// Writes the parks of the zebra and flamingo capture (D-3623) when ZOO_SORT_CAPTURE names a directory: each species in a
// steel pen with the other, at the pen's corner nearest the viewer (a guest just outside the fence in front of it) and at
// the corner farthest from it (the fence behind it, and a guest behind that), at every rotation. `sort-r<R><a|b>.park`
// holds the species the other way round on `b`; the `-bank` parks raise the land under the guest behind the pen by one land
// step; `sort-r<R><a|b>[-bank].json` holds the `openrct2-cli screenshot` arguments of the front and the back view. Skipped otherwise. The stills are RCT2-mode captures, never committed.
TEST_F(ZooAnimalPaint, WritesTheSortCapture)
{
    const char* dir = std::getenv("ZOO_SORT_CAPTURE");
    if (dir == nullptr)
        GTEST_SKIP() << "set ZOO_SORT_CAPTURE to write the zebra and flamingo capture";
    constexpr int32_t kWidth = 160;
    constexpr int32_t kHeight = 112;
    constexpr int32_t kNudge = 8; // units the animal stands from the corner fence
    buildPark();
    ASSERT_FALSE(HasFatalFailure());
    const auto zebraSpecies = loadSpeciesObject("zoo.animal.zebra");
    const auto flamingoSpecies = loadSpeciesObject("zoo.animal.flamingo");
    ASSERT_NE(zebraSpecies, kObjectEntryIndexNull);
    ASSERT_NE(flamingoSpecies, kObjectEntryIndexNull);
    const auto home = encloseAround(kEnclosureMin);
    ASSERT_FALSE(home.IsNull());
    auto* zebra = spawnAnimal(kEnclosureMin, home, zebraSpecies);
    auto* flamingo = spawnAnimal(kEnclosureMax, home, flamingoSpecies);
    ASSERT_NE(zebra, nullptr);
    ASSERT_NE(flamingo, nullptr);
    const auto zebraId = zebra->id;
    const auto flamingoId = flamingo->id;
    auto* frontGuest = Guest::generate(tileCentre({ 12, 12 }));
    auto* backGuest = Guest::generate(tileCentre({ 12, 12 }));
    ASSERT_NE(frontGuest, nullptr);
    ASSERT_NE(backGuest, nullptr);
    for (auto* guest : { frontGuest, backGuest })
        guest->outsideOfPark = false;
    const auto frontGuestId = frontGuest->id;
    const auto backGuestId = backGuest->id;

    const auto centreOfPen = CoordsXY{ (kEnclosureMin.x + kEnclosureMax.x + 1) * 16, (kEnclosureMin.y + kEnclosureMax.y + 1) * 16 };
    for (uint8_t rotation = 0; rotation < 4; rotation++)
    {
        // the pen's corner tile nearest the viewer, and the one farthest
        TileCoordsXY nearest = kEnclosureMin;
        TileCoordsXY farthest = kEnclosureMin;
        for (const auto& corner : { kEnclosureMin, kEnclosureMax, TileCoordsXY{ kEnclosureMin.x, kEnclosureMax.y },
                                    TileCoordsXY{ kEnclosureMax.x, kEnclosureMin.y } })
        {
            if (ScreenDepth(rotation, corner.toCoordsXY().toTileCentre() - centreOfPen)
                > ScreenDepth(rotation, nearest.toCoordsXY().toTileCentre() - centreOfPen))
                nearest = corner;
            if (ScreenDepth(rotation, corner.toCoordsXY().toTileCentre() - centreOfPen)
                < ScreenDepth(rotation, farthest.toCoordsXY().toTileCentre() - centreOfPen))
                farthest = corner;
        }
        // standing `kNudge` from the corner fences, and a guest on the tile beyond the corner
        const auto standAt = [&](const TileCoordsXY& corner) {
            const auto signX = corner.x == kEnclosureMin.x ? -1 : 1;
            const auto signY = corner.y == kEnclosureMin.y ? -1 : 1;
            const auto centre = tileCentre(corner);
            return CoordsXYZ{ centre.x + signX * (16 - kNudge), centre.y + signY * (16 - kNudge), centre.z };
        };
        const auto beyond = [&](const TileCoordsXY& corner) {
            const auto signX = corner.x == kEnclosureMin.x ? -1 : 1;
            const auto signY = corner.y == kEnclosureMin.y ? -1 : 1;
            return tileCentre({ corner.x + signX, corner.y + signY });
        };
        for (const bool zebraInFront : { true, false })
        {
            for (const bool bank : { false, true })
            {
                const auto frontId = zebraInFront ? zebraId : flamingoId;
                const auto backId = zebraInFront ? flamingoId : zebraId;
                // a bank one land step high behind the pen: the guest behind the animal stands above its sort box
                const auto bankTile = TileCoordsXY{ beyond(farthest) };
                auto* bankSurface = MapGetSurfaceElementAt(bankTile);
                ASSERT_NE(bankSurface, nullptr);
                const auto bankBase = bankSurface->getBaseZ();
                const auto bankRise = bank ? kLandStepZ : 0;
                bankSurface->setBaseZ(bankBase + bankRise);
                bankSurface->setClearanceZ(bankBase + bankRise);
                auto backGuestAt = beyond(farthest);
                backGuestAt.z += bankRise;
                gameState().entities.getEntity<Animal>(frontId)->moveTo(standAt(nearest));
                gameState().entities.getEntity<Animal>(backId)->moveTo(standAt(farthest));
                gameState().entities.getEntity<Guest>(frontGuestId)->moveTo(beyond(nearest));
                gameState().entities.getEntity<Guest>(backGuestId)->moveTo(backGuestAt);
                gameState().entities.updateEntitiesSpatialIndex();

                const auto stem = std::string(dir) + "/sort-r" + std::to_string(rotation) + (zebraInFront ? "a" : "b")
                    + (bank ? "-bank" : "");
                {
                    ParkFileExporter exporter;
                    FileStream stream(stem + ".park", FileMode::write);
                    exporter.Export(gameState(), stream, kParkFileSaveCompressionLevel);
                }
                const auto view = [&](const CoordsXYZ& animalAt, const CoordsXYZ& guestAt) {
                    const auto middle = CoordsXYZ{ (animalAt.x + guestAt.x) / 2, (animalAt.y + guestAt.y) / 2, animalAt.z };
                    return std::to_string(kWidth) + " " + std::to_string(kHeight) + " " + std::to_string(middle.x) + " "
                        + std::to_string(middle.y) + " " + std::to_string(middle.z) + " 0 " + std::to_string(rotation);
                };
                std::FILE* json = std::fopen((stem + ".json").c_str(), "w");
                ASSERT_NE(json, nullptr);
                std::fprintf(
                    json, "{\"front\":\"%s\",\"back\":\"%s\",\"frontSpecies\":\"%s\"}\n",
                    view(standAt(nearest), beyond(nearest)).c_str(), view(standAt(farthest), backGuestAt).c_str(),
                    zebraInFront ? "zebra" : "flamingo");
                std::fclose(json);
                bankSurface->setBaseZ(bankBase);
                bankSurface->setClearanceZ(bankBase);
            }
        }
    }
}
