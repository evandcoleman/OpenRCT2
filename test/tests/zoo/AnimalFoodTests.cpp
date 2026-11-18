/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAnimalFixture.h"

#include <algorithm>
#include <cstdlib>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/scenery/WallPlaceAction.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // Capybara object values (data/zoo/objects/zoo.animal.capybara).
    constexpr int32_t kWalkSpeed = 1;
    constexpr int32_t kDecayPerUpdate = 1;
    constexpr int32_t kMealSize = 64;
    constexpr uint32_t kNeedsPeriod = 128;

    // Directions as the game uses them: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
    constexpr Direction kWest = 0;
    constexpr Direction kNorth = 1;
    constexpr Direction kEast = 2;
} // namespace

class ZooAnimalFood : public ZooAnimalFixture
{
protected:
    EnclosureId home = EnclosureId::GetNull();
    EntityId animalId = EntityId::GetNull();

    void spawnHungry(const TileCoordsXY& tile, uint8_t fullness, uint16_t food)
    {
        buildPark();
        home = encloseAround({ 5, 5 });
        ASSERT_FALSE(home.IsNull());
        if (food > 0)
            GetZooState(gameState()).enclosures.addFood(home, food);
        auto* animal = spawnAnimal(tile, home);
        ASSERT_NE(animal, nullptr);
        animal->fullness = fullness;
        animalId = animal->id;
    }

    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }

    uint16_t stock()
    {
        return enclosure(home)->foodStock;
    }

    // U-shaped enclosure: arms x = 4 and x = 6 (y 4..7) joined along y = 7, the notch
    // (5, 4..6) walled off. The keeper path runs along y = 3, so the feed point is at the
    // top of the left arm and an animal in the right arm must walk round the bottom.
    void buildUShapedPark()
    {
        auto result = ScriptedParkBuilder(gameState(), *context)
                          .map(16, 16)
                          .flatLand(14)
                          .ownAll()
                          .fenceRect({ 4, 4 }, { 6, 7 })
                          .fence({ 4, 4 }, kEast)
                          .fence({ 4, 5 }, kEast)
                          .fence({ 4, 6 }, kEast)
                          .fence({ 6, 4 }, kWest)
                          .fence({ 6, 5 }, kWest)
                          .fence({ 6, 6 }, kWest)
                          .fence({ 5, 6 }, kNorth)
                          .pathLine({ 3, 3 }, { 7, 3 })
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
        home = encloseAround({ 4, 7 });
        ASSERT_FALSE(home.IsNull());
        ASSERT_EQ(enclosure(home)->tiles.size(), 9u);
        ASSERT_TRUE(enclosure(home)->feedPoint.has_value());
        ASSERT_EQ(TileCoordsXY(enclosure(home)->feedPoint->pathTile), TileCoordsXY(4, 3));
    }

    Animal& spawnIn(const TileCoordsXY& tile, uint8_t fullness, uint16_t food)
    {
        GetZooState(gameState()).enclosures.addFood(home, food);
        auto* spawned = spawnAnimal(tile, home);
        spawned->fullness = fullness;
        animalId = spawned->id;
        return *spawned;
    }
};


TEST_F(ZooAnimalFood, FullnessDecaysAtSpeciesRate)
{
    spawnHungry({ 6, 6 }, 200, 0);

    // Any window of K * 128 ticks holds exactly K staggered needs updates.
    constexpr uint32_t kUpdates = 10;
    tick(kUpdates * kNeedsPeriod);

    EXPECT_EQ(animal().fullness, 200 - kUpdates * kDecayPerUpdate);
    EXPECT_EQ(animal().welfare, ComputeWelfare(animal().needs()).welfare); // M4: the composite (D-1001)
}

TEST_F(ZooAnimalFood, StarvesWithoutFood)
{
    spawnHungry({ 6, 6 }, 3, 0);

    tick(5 * kNeedsPeriod);
    EXPECT_EQ(animal().fullness, 0);
    // Saturates at zero instead of wrapping around.
    tick(2 * kNeedsPeriod);
    EXPECT_EQ(animal().fullness, 0);
    EXPECT_NE(animal().state, AnimalState::eating);
}

TEST_F(ZooAnimalFood, EatsWhenStockAvailable)
{
    spawnHungry({ 6, 6 }, 50, 2);

    bool ate = false;
    for (uint32_t i = 0; i < 2000 && !ate; i++)
    {
        const auto before = animal().fullness;
        tick(1);
        if (stock() == 1)
        {
            ate = true;
            // One meal; a needs update may land on the same tick.
            EXPECT_GE(animal().fullness, before + kMealSize - kDecayPerUpdate);
            EXPECT_LE(animal().fullness, before + kMealSize);
        }
    }
    ASSERT_TRUE(ate);

    // Sated above the hunger threshold (96) for a while, so the second ration stays put.
    tick(1000);
    EXPECT_EQ(stock(), 1);
}

TEST_F(ZooAnimalFood, WalksToFeedTileWithoutTeleport)
{
    spawnHungry({ 7, 6 }, 50, 1);
    const auto* home_ = enclosure(home);
    ASSERT_TRUE(home_->feedPoint.has_value());
    // Path along y = 3 faces the fence; the view edge closest to the centroid (5.5, 5.5)
    // is the first of the tied (5,3) and (6,3), so the animal eats on tile (5,4).
    const TileCoordsXY feedTile{ 5, 4 };
    const auto tiles = home_->tiles;

    auto previous = animal().getLocation();
    bool walkedToFood = false;
    bool startedEating = false;
    for (uint32_t i = 0; i < 8 * kCapybaraTicksPerTile && !startedEating; i++)
    {
        tick(1);
        const auto& a = animal();
        ASSERT_NE(a.x, kLocationNull);
        const auto position = a.getLocation();
        const auto step = std::abs(position.x - previous.x) + std::abs(position.y - previous.y);
        ASSERT_LE(step, kWalkSpeed + 1) << "tick " << i;
        const TileCoordsXY tile{ CoordsXY{ position } };
        ASSERT_TRUE(std::binary_search(tiles.begin(), tiles.end(), tile, TileOrder{}));
        walkedToFood |= a.state == AnimalState::goingToFood;
        if (a.state == AnimalState::eating)
        {
            startedEating = true;
            EXPECT_EQ(tile, feedTile);
            EXPECT_EQ(a.anim, AnimalAnimation::eat);
        }
        previous = position;
    }
    EXPECT_TRUE(walkedToFood);
    EXPECT_TRUE(startedEating);
}

TEST_F(ZooAnimalFood, ReachesFeedPointRoundACorner)
{
    buildUShapedPark();
    spawnIn({ 6, 4 }, 50, 1);
    const auto tiles = enclosure(home)->tiles;

    auto previous = animal().getLocation();
    int32_t gaveUp = 0;
    bool startedEating = false;
    uint32_t ticks = 0;
    for (; ticks < 12 * kCapybaraTicksPerTile && !startedEating; ticks++)
    {
        const auto before = animal().state;
        tick(1);
        const auto& a = animal();
        ASSERT_NE(a.x, kLocationNull);
        const auto position = a.getLocation();
        ASSERT_LE(std::abs(position.x - previous.x) + std::abs(position.y - previous.y), kWalkSpeed + 1) << "tick " << ticks;
        const TileCoordsXY tile{ CoordsXY{ position } };
        ASSERT_TRUE(std::binary_search(tiles.begin(), tiles.end(), tile, TileOrder{})) << "tick " << ticks;
        gaveUp += before == AnimalState::goingToFood && a.state == AnimalState::idle;
        if (a.state == AnimalState::eating)
        {
            startedEating = true;
            EXPECT_EQ(tile, TileCoordsXY(4, 4));
        }
        previous = position;
    }
    EXPECT_TRUE(startedEating);
    EXPECT_EQ(gaveUp, 0);
    // Down 3 tiles, across 2, up 3, plus the walk inside the end tiles: ~ 9 tiles at the walk gait.
    EXPECT_LT(ticks, 9u * kCapybaraTicksPerTile);
}

TEST_F(ZooAnimalFood, UnreachableFeedPointRetriesAfterCooldown)
{
    buildUShapedPark();
    auto& a = spawnIn({ 6, 4 }, 50, 1);
    // Close the bottom of the U without letting the zoo recompute: the registry still says one
    // enclosure, but the feed point can no longer be reached from the right arm.
    const auto wallIndex = context->GetObjectManager().GetLoadedObjectEntryIndex(ScriptedParkBuilder::kDefaultFenceObject);
    gInUpdateCode = true;
    const GameActions::WallPlaceAction wall(
        wallIndex, { TileCoordsXY{ 5, 7 }.toCoordsXY(), 0 }, kEast, Drawing::Colour::black, Drawing::Colour::black,
        Drawing::Colour::black);
    ASSERT_EQ(GameActions::Execute(&wall, gameState()).error, GameActions::Status::ok);
    gInUpdateCode = false;

    const auto* species = context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara);
    const EnclosureMapView map;
    int32_t attempts = 0;
    for (uint32_t i = 0; i < 600; i++)
    {
        const AnimalEnvironment env{ species, GetZooState(gameState()).enclosures, map, i };
        const auto before = a.state;
        a.update(env);
        attempts += before != AnimalState::goingToFood && a.state == AnimalState::goingToFood;
        ASSERT_NE(a.state, AnimalState::eating);
    }
    // One attempt, then one per cooldown, instead of one every other tick.
    EXPECT_GE(attempts, 2);
    EXPECT_LE(attempts, 3);
}
