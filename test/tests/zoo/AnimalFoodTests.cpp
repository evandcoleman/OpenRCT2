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
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/entity/Animal.h>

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
};

TEST_F(ZooAnimalFood, FullnessDecaysAtSpeciesRate)
{
    spawnHungry({ 6, 6 }, 200, 0);

    // Any window of K * 128 ticks holds exactly K staggered needs updates.
    constexpr uint32_t kUpdates = 10;
    tick(kUpdates * kNeedsPeriod);

    EXPECT_EQ(animal().fullness, 200 - kUpdates * kDecayPerUpdate);
    EXPECT_EQ(animal().welfare, animal().fullness); // M1: welfare = fullness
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
    for (uint32_t i = 0; i < 1000 && !startedEating; i++)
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
