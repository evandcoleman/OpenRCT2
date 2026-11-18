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
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/terraform/WaterSetHeightAction.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/welfare/Habitat.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // Capybara object values (data/zoo/objects/zoo.animal.capybara).
    constexpr uint8_t kThirstDecay = 2;
    constexpr uint8_t kThirstyThreshold = 128;
    constexpr uint8_t kDrinkSize = 192;
    constexpr uint32_t kNeedsPeriod = 128;
    // Ten needs updates for every animal.
    constexpr uint32_t kTenUpdates = 10 * kNeedsPeriod;
    // Corner to far corner of the 4x4 fixture pen is six tiles at the capybara's walk (about 250 ticks a tile).
    constexpr uint32_t kMaxTicksToReachWater = 10 * kCapybaraTicksPerTile;

    constexpr Direction kEast = 2;
} // namespace

class ZooAnimalNeeds : public ZooAnimalFixture
{
protected:
    EnclosureId home = EnclosureId::GetNull();
    std::vector<EntityId> animalIds;

    void buildPen(uint32_t animals = 1, const TileCoordsXY& firstTile = { 4, 4 })
    {
        buildPark();
        home = encloseAround({ 5, 5 });
        ASSERT_FALSE(home.IsNull());
        for (uint32_t i = 0; i < animals; i++)
        {
            auto* animal = spawnAnimal(firstTile, home);
            ASSERT_NE(animal, nullptr);
            animalIds.push_back(animal->id);
        }
    }

    void place(const TileCoordsXY& tile, std::string_view object)
    {
        auto result = ScriptedParkBuilder(gameState(), *context).scenery(tile, object).finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    Animal& animal(size_t i = 0)
    {
        return *gameState().entities.getEntity<Animal>(animalIds[i]);
    }

    const EnclosureHabitat* habitat()
    {
        return GetZooState(gameState()).findHabitat(home);
    }

    bool tickUntilState(AnimalState state, uint32_t maxTicks)
    {
        for (uint32_t i = 0; i < maxTicks && animal().state != state; i++)
            tick(1);
        return animal().state == state;
    }
};

TEST_F(ZooAnimalNeeds, HabitatCountsTroughsAndEnrichment)
{
    buildPen();
    place({ 7, 7 }, kTroughObject);
    place({ 4, 7 }, kEnrichmentLogObject);
    tick(1); // the scenery actions marked the zoo dirty; this tick rescans

    const auto* scanned = habitat();
    ASSERT_NE(scanned, nullptr);
    EXPECT_EQ(scanned->troughs, 1);
    EXPECT_EQ(scanned->enrichmentItems, 1);
    EXPECT_EQ(scanned->waterTiles, 0);
    ASSERT_EQ(scanned->drinkPoints.size(), 1u);
    const auto& point = scanned->drinkPoints[0];
    EXPECT_EQ(point.source, (TileCoordsXY{ 7, 7 }));
    // First open neighbour in direction order is west (6, 7); the animal stands a quarter tile from
    // the trough, facing east toward it.
    EXPECT_EQ(point.spot, (CoordsXY{ 6 * 32 + 16 + 8, 7 * 32 + 16 }));
    EXPECT_EQ(point.facing, kEast);
}

// M5: the scan also counts terrain and foliage (scenery tagged "foliage"), one count per tile.
TEST_F(ZooAnimalNeeds, HabitatCountsFoliageTilesAndTerrain)
{
    buildPen();
    place({ 5, 5 }, kFoliageObjects[0]);
    place({ 6, 6 }, kFoliageObjects[2]);
    place({ 7, 7 }, kTroughObject);
    tick(1);

    const auto* scanned = habitat();
    ASSERT_NE(scanned, nullptr);
    EXPECT_EQ(scanned->tiles, 16);
    EXPECT_EQ(scanned->foliageTiles, 2);
    const auto grass = context->GetObjectManager().GetLoadedObjectEntryIndex("rct2.terrain_surface.grass");
    EXPECT_EQ(scanned->surfaces, (std::vector<SurfaceTileCount>{ { grass, 16 } }));
}

// The habitat need eases toward what the enclosure offers the species, like space.
TEST_F(ZooAnimalNeeds, HabitatNeedDriftsTowardTheEnclosuresScore)
{
    buildPen();
    place({ 7, 7 }, kTroughObject); // the action makes the next tick rescan and score the pen
    tick(1);

    // Capybara: grass (all 16 tiles), wants 40 % foliage (none) and a flooded tile (a trough scores half).
    const auto* targets = GetZooState(gameState()).findWelfareTargets(home, capybara);
    ASSERT_NE(targets, nullptr);
    EXPECT_EQ(targets->habitat.surface, 255);
    EXPECT_EQ(targets->habitat.foliage, 0);
    EXPECT_EQ(targets->habitat.water, kTroughOnlyWaterScore);
    constexpr uint8_t kExpected = (255 * kHabitatSurfaceWeight + kTroughOnlyWaterScore * kHabitatWaterWeight) / 100;
    EXPECT_EQ(targets->habitat.overall, kExpected);

    const auto before = animal().habitat;
    tickWithoutDung(kTenUpdates);
    EXPECT_EQ(animal().habitat, before - 10 * kHabitatDriftPerUpdate);

    tickWithoutDung(kTenUpdates * 4);
    EXPECT_EQ(animal().habitat, kExpected);
    EXPECT_EQ(animal().welfareBreakdown().contributions[static_cast<size_t>(AnimalNeed::habitat)],
              kExpected * kNeedWeights[static_cast<size_t>(AnimalNeed::habitat)] / 100);
}

TEST_F(ZooAnimalNeeds, FloodedTileCountsAsWater)
{
    buildPen();
    const auto surfaceZ = TileElementHeight(tileCentre({ 5, 6 }));
    auto action = GameActions::WaterSetHeightAction(TileCoordsXY{ 5, 6 }.toCoordsXY(), (surfaceZ / kCoordsZStep) + 2);
    ASSERT_EQ(GameActions::Execute(&action, gameState()).error, GameActions::Status::ok);
    tick(2); // outside the update loop the action is queued for the next tick; the tick after rescans

    const auto* scanned = habitat();
    ASSERT_NE(scanned, nullptr);
    EXPECT_EQ(scanned->waterTiles, 1);
    ASSERT_EQ(scanned->drinkPoints.size(), 1u);
    EXPECT_EQ(scanned->drinkPoints[0].spot, TileCoordsXY(5, 6).toCoordsXY().toTileCentre());
}

TEST_F(ZooAnimalNeeds, ThirstyAnimalWalksToTheTroughAndDrinks)
{
    buildPen();
    place({ 7, 7 }, kTroughObject);
    tick(1);
    animal().thirst = kThirstyThreshold - 28; // 100
    animal().fullness = 255;                  // not hungry, so water comes first

    ASSERT_TRUE(tickUntilState(AnimalState::drinking, kMaxTicksToReachWater));
    const auto& point = habitat()->drinkPoints[0];
    EXPECT_EQ((CoordsXY{ animal().x, animal().y }), point.spot);
    EXPECT_EQ(animal().orientation >> 3, point.facing);

    const auto before = animal().thirst;
    ASSERT_TRUE(tickUntilState(AnimalState::idle, kMaxTicksToReachWater));
    EXPECT_GE(animal().thirst, std::min(255, before + kDrinkSize - kThirstDecay));
}

TEST_F(ZooAnimalNeeds, WithoutWaterThirstFallsAndHealthFollows)
{
    buildPen();
    tick(1);
    animal().thirst = 40; // below kCriticalNeed
    animal().health = 255;

    tick(kTenUpdates);

    EXPECT_EQ(animal().thirst, 40 - 10 * kThirstDecay);
    EXPECT_EQ(animal().health, 255 - 10 * kHealthLossPerUpdate);
    EXPECT_LE(animal().welfare, animal().thirst + kWorstNeedAllowance);
    EXPECT_NE(animal().state, AnimalState::goingToWater) << "nothing to drink from";
}

TEST_F(ZooAnimalNeeds, EnrichmentFadesWithoutItemsAndHoldsWithThem)
{
    buildPen(2);
    tick(kTenUpdates);
    EXPECT_EQ(animal().enrichment, 255 - 10 * kEnrichmentDriftPerUpdate);

    place({ 4, 7 }, kEnrichmentLogObject); // capybaras want one item
    tick(1);
    tick(kTenUpdates);
    EXPECT_EQ(animal().enrichment, 255);
}

TEST_F(ZooAnimalNeeds, CrowdedPenLowersSpace)
{
    // 16 tiles, 4 per capybara: 8 capybaras have half the space they want (target 127).
    buildPen(8);
    tick(kTenUpdates);
    for (size_t i = 0; i < animalIds.size(); i++)
        EXPECT_EQ(animal(i).space, 255 - 10 * kSpaceDriftPerUpdate) << "animal " << i;
}

TEST_F(ZooAnimalNeeds, RoomyPenKeepsFullSpace)
{
    buildPen(4);
    tick(kTenUpdates);
    for (size_t i = 0; i < animalIds.size(); i++)
        EXPECT_EQ(animal(i).space, 255) << "animal " << i;
}

TEST_F(ZooAnimalNeeds, WelfareIsTheCompositeOfTheNeeds)
{
    buildPen();
    tick(1);
    animal().thirst = 90;
    animal().enrichment = 120;
    tick(kNeedsPeriod);
    EXPECT_EQ(animal().welfare, ComputeWelfare(animal().needs()).welfare);
    EXPECT_LT(animal().welfare, 255);
}

TEST_F(ZooAnimalNeeds, ThoughtsReflectUnmetNeeds)
{
    buildPen();
    tick(1);
    animal().thirst = 10;
    const auto thoughts = animal().thoughts(context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara));
    EXPECT_NE(std::find(thoughts.begin(), thoughts.end(), AnimalThought::thirsty), thoughts.end());
}

TEST_F(ZooAnimalNeeds, OpenedPenLetsAnimalsEscape)
{
    buildPen(1, { 7, 5 });
    // Open the east fence beside the animal: the region is no longer enclosed.
    auto result = ScriptedParkBuilder(gameState(), *context).removeFence({ 7, 5 }, kEast).finish();
    ASSERT_TRUE(result.success) << result.error;
    tick(1);
    ASSERT_FALSE(animal().isHoused());

    bool leftThePen = false;
    // Loose, it runs (0.23 tiles a second) toward random spots within three tiles, pausing between them. Finding a
    // one-tile gap at that pace can outlast the ten-day escape deadline (EscapeDeadlineReached), which removes the
    // animal; that deadline has its own tests, so it is held off here.
    for (uint32_t i = 0; i < 32768 && !leftThePen; i++)
    {
        animal().escapedDays = 0;
        tick(1);
        const TileCoordsXY tile{ CoordsXY{ animal().x, animal().y } };
        leftThePen = tile.x < kEnclosureMin.x || tile.x > kEnclosureMax.x || tile.y < kEnclosureMin.y
            || tile.y > kEnclosureMax.y;
    }
    EXPECT_TRUE(leftThePen) << "an escaped animal wanders out through the gap";
    EXPECT_EQ(animal().state, AnimalState::unhoused);
}

TEST_F(ZooAnimalNeeds, MapViewReportsWaterDepth)
{
    buildPen();
    const TileCoordsXY tile{ 5, 6 };
    const auto surfaceZ = TileElementHeight(tileCentre(tile));
    auto action = GameActions::WaterSetHeightAction(tile.toCoordsXY(), (surfaceZ / kCoordsZStep) + 4);
    ASSERT_EQ(GameActions::Execute(&action, gameState()).error, GameActions::Status::ok);
    tick(1);

    EXPECT_EQ(EnclosureMapView().contents(tile).waterDepth, 4 * kCoordsZStep);
    EXPECT_EQ(EnclosureMapView().contents({ 5, 5 }).waterDepth, 0);
}
