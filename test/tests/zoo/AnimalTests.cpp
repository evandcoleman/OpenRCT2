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
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/entity/Animal.h>
#include <set>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // Per-tick trace of one animal (motion invariants, game-presentation rules).
    struct TraceSample
    {
        CoordsXYZ position;
        bool visible;
        AnimalState state;
    };
} // namespace

class ZooAnimal : public ZooAnimalFixture
{
protected:
    std::vector<TraceSample> trace(EntityId id, uint32_t ticks)
    {
        std::vector<TraceSample> samples;
        samples.reserve(ticks);
        for (uint32_t i = 0; i < ticks; i++)
        {
            tick(1);
            const auto* animal = gameState().entities.getEntity<Animal>(id);
            if (animal == nullptr)
            {
                ADD_FAILURE() << "animal vanished at tick " << i;
                break;
            }
            samples.push_back({ animal->getLocation(), animal->x != kLocationNull, animal->state });
        }
        return samples;
    }
};

TEST_F(ZooAnimal, StaysInsideEnclosureFor20Days)
{
    buildPark();
    const auto id = encloseAround({ 5, 5 });
    ASSERT_FALSE(id.IsNull());
    auto* animal = spawnAnimal({ 5, 5 }, id);
    ASSERT_NE(animal, nullptr);
    const auto animalId = animal->id;
    const auto tiles = enclosure(id)->tiles;

    constexpr uint32_t kTicksPer20Days = 20 * 546;
    std::set<std::pair<int32_t, int32_t>> visited;
    for (const auto& sample : trace(animalId, kTicksPer20Days))
    {
        const TileCoordsXY tile{ CoordsXY{ sample.position } };
        ASSERT_TRUE(std::binary_search(tiles.begin(), tiles.end(), tile, TileOrder{}))
            << "left the enclosure at tile " << tile.x << "," << tile.y;
        visited.insert({ tile.x, tile.y });
    }
    // Not vacuous: it actually roamed.
    EXPECT_GE(visited.size(), 4u);
    EXPECT_EQ(gameState().entities.getEntity<Animal>(animalId)->enclosure, id);
}

TEST_F(ZooAnimal, NoTeleport)
{
    buildPark();
    const auto id = encloseAround({ 5, 5 });
    auto* animal = spawnAnimal({ 5, 5 }, id);
    ASSERT_NE(animal, nullptr);
    const auto animalId = animal->id;
    const int32_t walkSpeed = 1; // capybara object

    auto previous = animal->getLocation();
    int32_t moves = 0;
    for (const auto& sample : trace(animalId, 4000))
    {
        ASSERT_TRUE(sample.visible);
        const auto step = std::abs(sample.position.x - previous.x) + std::abs(sample.position.y - previous.y);
        ASSERT_LE(step, walkSpeed + 1);
        ASSERT_EQ(sample.position.z, previous.z); // flat ground
        moves += step > 0 ? 1 : 0;
        previous = sample.position;
    }
    EXPECT_GT(moves, 100);
}

TEST_F(ZooAnimal, NotCountedAsMisc)
{
    buildPark();
    const auto id = encloseAround({ 5, 5 });
    const auto miscBefore = gameState().entities.getMiscEntityCount();

    for (int32_t i = 0; i < 10; i++)
        ASSERT_NE(spawnAnimal({ 4 + (i % 4), 4 + (i / 4) }, id), nullptr);

    EXPECT_EQ(gameState().entities.getMiscEntityCount(), miscBefore);
    EXPECT_EQ(gameState().entities.getEntityListCount(EntityType::animal), 10u);
}

TEST_F(ZooAnimal, KeepsEnclosureWhileOccupied)
{
    buildPark();
    const auto id = encloseAround({ 5, 5 });
    auto* animal = spawnAnimal({ 5, 5 }, id);
    const auto animalId = animal->id;

    // An unrelated action marks enclosures dirty; the occupied enclosure survives the recompute.
    GetZooState(gameState()).enclosuresDirty = true;
    tick(1);
    EXPECT_NE(enclosure(id), nullptr);
    EXPECT_EQ(gameState().entities.getEntity<Animal>(animalId)->enclosure, id);
}
