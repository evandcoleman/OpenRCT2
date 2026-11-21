/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAnimalFixture.h"

#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/scenery/SmallSceneryRemoveAction.h>
#include <openrct2/actions/terraform/WaterSetHeightAction.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/SmallSceneryElement.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/care/WaterSupply.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint8_t kThirsty = 100; // under the capybara's thirsty threshold (128)
    // Across the 4x4 fixture pen (six tiles) at the capybara walk, then the drink.
    constexpr uint32_t kMaxTicksPerDrink = 10 * ZooTest::kCapybaraTicksPerTile;
    constexpr TileCoordsXY kTrough{ 7, 7 };
    constexpr TileCoordsXY kSecondTrough{ 4, 7 };
} // namespace

class ZooWater : public ZooAnimalFixture
{
protected:
    EnclosureId home = EnclosureId::GetNull();
    EntityId animalId;

    void buildPen()
    {
        buildPark();
        home = encloseAround({ 5, 5 });
        ASSERT_FALSE(home.IsNull());
        auto* animal = spawnAnimal({ 5, 4 }, home);
        ASSERT_NE(animal, nullptr);
        animalId = animal->id;
    }

    void place(const TileCoordsXY& tile)
    {
        auto result = ScriptedParkBuilder(gameState(), *context).scenery(tile, kTroughObject).finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }

    ZooState& zoo()
    {
        return GetZooState(gameState());
    }

    const EnclosureHabitat& habitat()
    {
        const auto* scanned = zoo().findHabitat(home);
        EXPECT_NE(scanned, nullptr);
        return *scanned;
    }

    const SmallSceneryElement* troughElement(const TileCoordsXY& tile)
    {
        for (const auto* scenery : TileElementsView<SmallSceneryElement>(tile))
            return scenery;
        return nullptr;
    }

    // The trough's saved level, or -1 when it has no record.
    int32_t levelOf(const TileCoordsXY& tile)
    {
        const auto* element = troughElement(tile);
        if (element == nullptr)
            return -1;
        for (const auto& trough : zoo().troughLevels)
        {
            if (trough.tile == tile && trough.baseZ == element->getBaseZ())
                return trough.level;
        }
        return -1;
    }

    void setLevel(const TileCoordsXY& tile, uint16_t level)
    {
        const auto* element = troughElement(tile);
        ASSERT_NE(element, nullptr);
        for (auto& trough : zoo().troughLevels)
        {
            if (trough.tile == tile && trough.baseZ == element->getBaseZ())
            {
                trough.level = level;
                return;
            }
        }
        FAIL() << "no trough record";
    }

    // Makes the animal thirsty (not hungry) and ticks until it has finished a drink; false if it never drank.
    bool drinkOnce()
    {
        animal().thirst = kThirsty;
        animal().fullness = 255;
        bool drank = false;
        for (uint32_t i = 0; i < kMaxTicksPerDrink; i++)
        {
            tick(1);
            drank = drank || animal().state == AnimalState::drinking;
            if (drank && animal().state != AnimalState::drinking)
                return animal().thirst > kThirsty;
        }
        return false;
    }
};

TEST_F(ZooWater, DrinkDrainsTrough)
{
    buildPen();
    place(kTrough);
    tick(1);
    ASSERT_EQ(levelOf(kTrough), kTroughCapacityDrinks);

    ASSERT_TRUE(drinkOnce());
    EXPECT_EQ(levelOf(kTrough), kTroughCapacityDrinks - 1);
    ASSERT_TRUE(drinkOnce());
    EXPECT_EQ(levelOf(kTrough), kTroughCapacityDrinks - 2);
}

TEST_F(ZooWater, EmptyTroughNotADrinkPoint)
{
    buildPen();
    place(kTrough);
    tick(1);
    setLevel(kTrough, 1);

    ASSERT_TRUE(drinkOnce()); // the last drink
    EXPECT_EQ(levelOf(kTrough), 0);
    tick(1); // the habitat follows the water on the next tick
    EXPECT_TRUE(habitat().drinkPoints.empty());
    EXPECT_EQ(habitat().troughs, 0);
    EXPECT_EQ(habitat().emptyTroughs, 1);
    EXPECT_FALSE(drinkOnce()) << "nothing left to drink";
    EXPECT_EQ(levelOf(kTrough), 0);
    EXPECT_NE(animal().state, AnimalState::goingToWater);
}

TEST_F(ZooWater, EmptyTroughDropsHabitatWater)
{
    buildPen();
    place(kTrough);
    tick(1);
    const auto* full = zoo().findWelfareTargets(home, capybara);
    ASSERT_NE(full, nullptr);
    EXPECT_EQ(full->habitat.water, kTroughOnlyWaterScore); // the capybara wants a pond; a trough is half marks
    const auto fullOverall = full->habitat.overall; // the rescan replaces the targets
    setLevel(kTrough, 1);

    ASSERT_TRUE(drinkOnce());
    tick(1);
    const auto* dry = zoo().findWelfareTargets(home, capybara);
    ASSERT_NE(dry, nullptr);
    EXPECT_EQ(dry->habitat.water, 0);
    EXPECT_LT(dry->habitat.overall, fullOverall);
}

TEST_F(ZooWater, FloodedTileNeverEmpties)
{
    buildPen();
    const auto surfaceZ = TileElementHeight(tileCentre({ 6, 6 }));
    auto action = GameActions::WaterSetHeightAction(TileCoordsXY{ 6, 6 }.toCoordsXY(), (surfaceZ / kCoordsZStep) + 2);
    ASSERT_EQ(GameActions::Execute(&action, gameState()).error, GameActions::Status::ok);
    tick(2);
    ASSERT_EQ(habitat().waterTiles, 1);

    for (uint16_t i = 0; i < kTroughCapacityDrinks + 2; i++)
        ASSERT_TRUE(drinkOnce()) << i;
    EXPECT_EQ(habitat().drinkPoints.size(), 1u);
    EXPECT_TRUE(zoo().troughLevels.empty()) << "ponds are not troughs";
}

// M17 (part C): a scripted pond is dug one land step into the ground, its surface level with the land around it,
// not a block of water standing a step above the pen.
TEST_F(ZooWater, ScriptedPondIsSunkIntoTheGround)
{
    buildPen();
    constexpr TileCoordsXY kPond{ 6, 6 };
    const auto groundZ = TileElementHeight(tileCentre({ 6, 5 }));
    auto result = ScriptedParkBuilder(gameState(), *context).pond(kPond).finish();
    ASSERT_TRUE(result.success) << result.error;

    const auto* surface = MapGetSurfaceElementAt(kPond);
    ASSERT_NE(surface, nullptr);
    EXPECT_GT(surface->getWaterHeight(), surface->getBaseZ()) << "water over the pond bed";
    for (const TileCoordsXY neighbour : { TileCoordsXY{ 5, 6 }, TileCoordsXY{ 7, 6 }, TileCoordsXY{ 6, 5 }, TileCoordsXY{ 6, 7 } })
    {
        const auto* ground = MapGetSurfaceElementAt(neighbour);
        ASSERT_NE(ground, nullptr);
        EXPECT_LE(surface->getWaterHeight(), ground->getBaseZ()) << "no higher than the ground at " << neighbour.x << ","
                                                                 << neighbour.y;
    }
    EXPECT_EQ(surface->getWaterHeight(), groundZ) << "level with the pen";

    tick(2);
    EXPECT_EQ(habitat().waterTiles, 1) << "still counts as standing water";

    // The animal (a capybara, which does not swim) drinks from the bank (D-3590): level ground all the way, so no drop to
    // the pond bed on the way to its drink.
    animal().thirst = kThirsty;
    animal().fullness = 255;
    int32_t biggestDrop = 0;
    auto lastZ = animal().z;
    for (uint32_t i = 0; i < kMaxTicksPerDrink && animal().state != AnimalState::drinking; i++)
    {
        tick(1);
        biggestDrop = std::max<int32_t>(biggestDrop, std::abs(animal().z - lastZ));
        lastZ = animal().z;
    }
    ASSERT_EQ(animal().state, AnimalState::drinking) << "the animal drinks at the pond";
    const TileCoordsXY standing{ CoordsXY{ animal().x, animal().y } };
    EXPECT_EQ(std::abs(standing.x - kPond.x) + std::abs(standing.y - kPond.y), 1) << "on the bank beside the pond";
    EXPECT_EQ(animal().z, groundZ) << "at the water's surface level";
    EXPECT_EQ(biggestDrop, 0) << "no step down into the pond";
}

TEST_F(ZooWater, LevelsSurviveRecompute)
{
    buildPen();
    place(kTrough);
    tick(1);
    setLevel(kTrough, 3);

    zoo().enclosuresDirty = true;
    tick(1);
    EXPECT_EQ(levelOf(kTrough), 3);
    place(kSecondTrough); // a map change: every pen is recomputed
    tick(1);
    EXPECT_EQ(levelOf(kTrough), 3);
}

TEST_F(ZooWater, NewTroughStartsFull)
{
    buildPen();
    place(kTrough);
    tick(1);
    setLevel(kTrough, 0);
    place(kSecondTrough);
    tick(1);
    EXPECT_EQ(levelOf(kSecondTrough), kTroughCapacityDrinks);
    EXPECT_EQ(levelOf(kTrough), 0);
    EXPECT_EQ(habitat().troughs, 1);
    EXPECT_EQ(habitat().emptyTroughs, 1);

    // A removed trough loses its record; one put back starts full.
    const auto* element = troughElement(kTrough);
    ASSERT_NE(element, nullptr);
    auto remove = GameActions::SmallSceneryRemoveAction(
        { kTrough.toCoordsXY(), element->getBaseZ() }, element->getSceneryQuadrant(), element->getEntryIndex());
    ASSERT_EQ(GameActions::Execute(&remove, gameState()).error, GameActions::Status::ok);
    tick(2);
    EXPECT_EQ(zoo().troughLevels.size(), 1u);
    place(kTrough);
    tick(1);
    EXPECT_EQ(levelOf(kTrough), kTroughCapacityDrinks);
}
