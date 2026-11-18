/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTestFixture.h"

#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/world/Park.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/care/Care.h>
#include <openrct2/zoo/care/WaterSupply.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <algorithm>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;
using OpenRCT2::Zoo::ScriptedParkBuilder;

using ZooScriptedPark = ZooTestFixture;

TEST_F(ZooScriptedPark, BuildsOpenParkWithPathLoop)
{
    // Spawn path (1..2,16) -> entrance (3,16, facing +x into the park) -> stub (4..7,16) -> 9x9 loop (8..16, 12..20).
    auto result = ScriptedParkBuilder(gameState(), *context)
                      .map(32, 32)
                      .flatLand(14)
                      .ownAll()
                      .unown({ 1, 16 }, { 2, 16 })
                      .parkEntrance({ 3, 16 }, 2)
                      .pathLine({ 1, 16 }, { 2, 16 })
                      .peepSpawn({ 1, 16 }, 0)
                      .pathLine({ 4, 16 }, { 8, 16 })
                      .pathLine({ 8, 12 }, { 16, 12 })
                      .pathLine({ 16, 12 }, { 16, 20 })
                      .pathLine({ 16, 20 }, { 8, 20 })
                      .pathLine({ 8, 20 }, { 8, 12 })
                      .entranceFee(0)
                      .openPark()
                      .finish();
    ASSERT_TRUE(result.success) << result.error;

    constexpr size_t kOutsidePath = 2;
    constexpr size_t kStub = 4;
    constexpr size_t kLoopPerimeter = 4 * 8;
    EXPECT_EQ(gameState().mapSize, TileCoordsXY(32, 32));
    EXPECT_EQ(countPathTiles(), kOutsidePath + kStub + kLoopPerimeter);
    EXPECT_TRUE(Park::IsOpen(gameState().park));
    EXPECT_EQ(gLegacyScene, LegacyScene::playing);

    seed();
    tickDays(2);
    EXPECT_GT(gameState().park.numGuestsInPark, 0u);
}

TEST_F(ZooScriptedPark, ReportsFirstFailingAction)
{
    // A path off the map edge must fail the build with a message, not crash.
    auto result = ScriptedParkBuilder(gameState(), *context).map(16, 16).pathLine({ 0, 4 }, { 3, 4 }).finish();
    EXPECT_FALSE(result.success);
    EXPECT_FALSE(result.error.empty());
    EXPECT_EQ(gLegacyScene, LegacyScene::playing);
}

// M12 (D-2209): an inherited zoo's troubles, set up as the editor would leave them.
namespace
{
    constexpr std::string_view kCapybara = "zoo.animal.capybara";
    constexpr std::string_view kTrough = "zoo.scenery_small.water_trough";
    constexpr TileCoordsXY kTroughTile{ 7, 7 };
    constexpr TileCoordsXY kPenTiles[] = { { 5, 5 }, { 6, 5 }, { 5, 6 } };
    constexpr TileCoordsXY kOutside{ 10, 10 };

    // A 4x4 pen (4..7) with a trough and three capybaras, before finish().
    ScriptedParkBuilder& TroubledPen(ScriptedParkBuilder& builder)
    {
        builder.map(16, 16).flatLand(14).ownAll().fenceRect({ 4, 4 }, { 7, 7 }).scenery(kTroughTile, kTrough);
        for (const auto& tile : kPenTiles)
            builder.animal(tile, kCapybara);
        return builder;
    }

    std::vector<Zoo::Animal*> AnimalsById()
    {
        std::vector<Zoo::Animal*> animals;
        for (auto* animal : EntityList<Zoo::Animal>())
            animals.push_back(animal);
        std::sort(animals.begin(), animals.end(), [](const Zoo::Animal* a, const Zoo::Animal* b) {
            return a->id.ToUnderlying() < b->id.ToUnderlying();
        });
        return animals;
    }
} // namespace

TEST_F(ZooScriptedPark, GivesTheFirstAnimalsOfASpeciesACondition)
{
    seed();
    ScriptedParkBuilder builder(gameState(), *context);
    const auto result = TroubledPen(builder)
                            .animalCare(kCapybara, 1, Zoo::AnimalCondition::injured)
                            .animalCare(kCapybara, 1, Zoo::AnimalCondition::ill)
                            .finish();
    ASSERT_TRUE(result.success) << result.error;
    const auto animals = AnimalsById();
    ASSERT_EQ(animals.size(), 3u);
    EXPECT_EQ(animals[0]->condition, Zoo::AnimalCondition::injured);
    EXPECT_EQ(animals[1]->condition, Zoo::AnimalCondition::ill) << "the first without one";
    EXPECT_EQ(animals[2]->condition, Zoo::AnimalCondition::none);
    EXPECT_EQ(animals[1]->conditionDays, 0);

    ScriptedParkBuilder again(gameState(), *context);
    EXPECT_FALSE(TroubledPen(again).animalCare(kCapybara, 4, Zoo::AnimalCondition::ill).finish().success)
        << "only three capybaras";
}

TEST_F(ZooScriptedPark, DriesTheTroughsInARectangle)
{
    seed();
    ScriptedParkBuilder builder(gameState(), *context);
    const auto result = TroubledPen(builder).dryTroughs({ 4, 4 }, { 7, 7 }).openPark().finish();
    ASSERT_TRUE(result.success) << result.error;
    const auto baseZ = MapGetSurfaceElementAt(kTroughTile)->getBaseZ();
    EXPECT_EQ(Zoo::TroughLevelAt(Zoo::GetZooState(gameState()).troughLevels, kTroughTile, baseZ), 0);
    tickDays(1);
    EXPECT_EQ(Zoo::TroughLevelAt(Zoo::GetZooState(gameState()).troughLevels, kTroughTile, baseZ), 0)
        << "still dry once the pens are scanned";
}

TEST_F(ZooScriptedPark, LetsAnAnimalOutWithItsHomeKnown)
{
    seed();
    ScriptedParkBuilder builder(gameState(), *context);
    const auto result = TroubledPen(builder).escapee(kCapybara, kOutside).openPark().finish();
    ASSERT_TRUE(result.success) << result.error;
    tickDays(1);
    const auto animals = AnimalsById();
    ASSERT_EQ(animals.size(), 3u);
    EXPECT_FALSE(animals[2]->isHoused()) << "the newest capybara";
    EXPECT_EQ(animals[2]->homeTile, kPenTiles[2]);
    EXPECT_GT(animals[2]->escapedDays, 0);
    EXPECT_TRUE(animals[0]->isHoused());
}
