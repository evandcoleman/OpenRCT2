/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FakeEnclosureMapView.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/scenery/WallPlaceAction.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/Slope.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/enclosure/PlacementCheck.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/Scenarios.h>

#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <utility>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// M5 scope 6: pens on uneven ground. Zoo fences have no sloped sprites (isAllowedOnSlope false), so a
// pen's fence line must run along flat or ridge edges, while the ground inside may be any shape (D-1411).
namespace
{
    constexpr int32_t kLandStep = 2 * kCoordsZStep;
    constexpr std::array kZooFences{ kWoodFenceObject, kSteelFenceObject, kGateObject };
} // namespace

class ZooSlopedPen : public ZooTestFixture
{
protected:
    int32_t ground{};

    void buildFlat(const TileCoordsXY& lo, const TileCoordsXY& hi, bool fence = true)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll();
        if (fence)
            builder.fenceRect(lo, hi);
        const auto built = builder.finish();
        ASSERT_TRUE(built.success) << built.error;
        ground = MapGetSurfaceElementAt(TileCoordsXY{ 1, 1 })->getBaseZ();
    }

    // A one-step hill on (6,5) with its eight neighbours sloped up toward it: smooth ground.
    void raiseHill()
    {
        auto* top = MapGetSurfaceElementAt(TileCoordsXY{ 6, 5 });
        top->setBaseZ(ground + kLandStep);
        top->setClearanceZ(ground + kLandStep);
        const std::array<std::pair<TileCoordsXY, uint8_t>, 8> slopes{ {
            { { 5, 5 }, kTileSlopeNESideUp },
            { { 7, 5 }, kTileSlopeSWSideUp },
            { { 6, 6 }, kTileSlopeSESideUp },
            { { 6, 4 }, kTileSlopeNWSideUp },
            { { 5, 6 }, kTileSlopeECornerUp },
            { { 7, 6 }, kTileSlopeSCornerUp },
            { { 5, 4 }, kTileSlopeNCornerUp },
            { { 7, 4 }, kTileSlopeWCornerUp },
        } };
        for (const auto& [tile, slope] : slopes)
            MapGetSurfaceElementAt(tile)->setSlope(slope);
    }

    GameActions::Result placeWall(const TileCoordsXY& tile, Direction edge, std::string_view object)
    {
        auto& objects = context->GetObjectManager();
        if (objects.LoadObject(object) == nullptr)
            return GameActions::Result(GameActions::Status::invalidParameters, kStringIdNone, kStringIdNone);
        const GameActions::WallPlaceAction place(
            objects.GetLoadedObjectEntryIndex(object), { tile.toCoordsXY(), 0 }, edge, Drawing::Colour::black,
            Drawing::Colour::black, Drawing::Colour::black);
        gInUpdateCode = true;
        auto result = GameActions::Execute(&place, gameState());
        gInUpdateCode = false;
        return result;
    }
};

TEST_F(ZooSlopedPen, TheHillIsSmooth)
{
    // Guards the fixture: ground heights agree across every edge of the hill (no hidden cliff).
    buildFlat({ 3, 2 }, { 9, 8 });
    raiseHill();
    for (int32_t y = 3; y <= 7; y++)
        for (int32_t x = 4; x <= 8; x++)
            for (const CoordsXY step : { CoordsXY{ 1, 0 }, CoordsXY{ 0, 1 } })
            {
                const auto edge = TileCoordsXY{ x, y }.toCoordsXY() + CoordsXY{ step.x * 31, step.y * 31 } + CoordsXY{ 8, 8 };
                const auto a = TileElementHeight(edge);
                const auto b = TileElementHeight(edge + step);
                EXPECT_LE(std::abs(a - b), 1) << x << "," << y << " step " << step.x << "," << step.y;
            }
}

TEST_F(ZooSlopedPen, AHillInsideAFlatFenceLineIsOnePen)
{
    buildFlat({ 3, 2 }, { 9, 8 });
    raiseHill();
    const EnclosureMapView map;
    const auto region = DetectRegion(map, { 6, 5 });
    ASSERT_TRUE(region.enclosed);
    EXPECT_EQ(region.tiles.size(), 7u * 7u);
    const auto check = CheckAnimalPlacement(map, { 5, 4 });
    EXPECT_TRUE(check.enclosed);
    EXPECT_EQ(check.error, kStringIdNone);
}

TEST_F(ZooSlopedPen, AnimalsWalkOverTheHillWithoutJumps)
{
    buildFlat({ 3, 2 }, { 9, 8 });
    raiseHill();
    auto built = ScriptedParkBuilder(gameState(), *context).animal({ 6, 5 }).animal({ 4, 3 }).finish();
    ASSERT_TRUE(built.success) << built.error;

    std::vector<std::string> violations;
    std::map<EntityId, CoordsXYZ> previous;
    int32_t highest = ground;
    for (uint32_t t = 0; t < 4000; t++)
    {
        tick(1);
        for (const auto* animal : EntityList<Animal>())
        {
            const auto now = animal->getLocation();
            EXPECT_EQ(now.z, TileElementHeight(now)) << "off the ground at tick " << t;
            highest = std::max(highest, now.z);
            if (const auto it = previous.find(animal->id); it != previous.end())
            {
                const auto step = std::abs(now.x - it->second.x) + std::abs(now.y - it->second.y);
                if ((step > 2 || std::abs(now.z - it->second.z) > 2) && violations.size() < 5)
                    violations.push_back("tick " + std::to_string(t) + " moved " + std::to_string(step) + " rose "
                                         + std::to_string(now.z - it->second.z));
            }
            previous[animal->id] = now;
            ASSERT_TRUE(animal->isHoused()) << "tick " << t;
        }
    }
    EXPECT_TRUE(violations.empty()) << violations.front();
    EXPECT_GT(highest, ground) << "never walked on the hill: the check above proved nothing";
}

TEST_F(ZooSlopedPen, ZooFencesRefuseASlopedEdgeSoThePenStaysOpen)
{
    buildFlat({ 3, 2 }, { 9, 8 });
    auto removed = ScriptedParkBuilder(gameState(), *context).removeFence({ 5, 8 }, kNorth).finish();
    ASSERT_TRUE(removed.success) << removed.error;
    // (5,8) rises toward +x, so its +y edge, on the pen's north fence line, slopes.
    MapGetSurfaceElementAt(TileCoordsXY{ 5, 8 })->setSlope(kTileSlopeNESideUp);
    const EnclosureMapView map;
    ASSERT_EQ(map.edgeTopZ({ 5, 8 }, kNorth), ground + kLandStep);

    for (const auto object : kZooFences)
        EXPECT_NE(placeWall({ 5, 8 }, kNorth, object).error, GameActions::Status::ok) << object;

    EXPECT_EQ(DetectRegion(map, { 5, 5 }).reason, RegionReason::leak);
    const auto check = CheckAnimalPlacement(map, { 5, 5 });
    EXPECT_FALSE(check.enclosed);
    EXPECT_EQ(check.error, STR_ZOO_AREA_NOT_ENCLOSED);
}

TEST_F(ZooSlopedPen, EveryZooFenceHoldsOnARidge)
{
    for (const auto object : kZooFences)
    {
        SCOPED_TRACE(std::string(object));
        buildFlat({ 3, 4 }, { 8, 6 });
        // Ridge between x = 5 and x = 6: (5,y) rises toward +x, (6,y) toward -x. The ridge edge is level.
        for (int32_t y = 4; y <= 6; y++)
        {
            MapGetSurfaceElementAt(TileCoordsXY{ 5, y })->setSlope(kTileSlopeNESideUp);
            MapGetSurfaceElementAt(TileCoordsXY{ 6, y })->setSlope(kTileSlopeSWSideUp);
        }
        for (int32_t y = 4; y <= 6; y++)
            ASSERT_EQ(placeWall({ 5, y }, kEast, object).error, GameActions::Status::ok) << "y " << y;

        const EnclosureMapView map;
        const auto west = DetectRegion(map, { 4, 5 });
        ASSERT_TRUE(west.enclosed);
        EXPECT_EQ(west.tiles.size(), 9u); // x 3..5: the far side of the ridge stays out
        const auto east = DetectRegion(map, { 7, 5 });
        ASSERT_TRUE(east.enclosed);
        EXPECT_EQ(east.tiles.size(), 9u);
    }
}
