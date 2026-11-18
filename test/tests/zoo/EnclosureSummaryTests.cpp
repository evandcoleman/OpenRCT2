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
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/care/WaterSupply.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/presentation/EnclosureSummary.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// What the enclosure window shows, computed without any UI.
class ZooEnclosureSummary : public ZooAnimalFixture
{
};

TEST_F(ZooEnclosureSummary, UnknownEnclosureHasNoSummary)
{
    buildPark();
    EXPECT_FALSE(SummariseEnclosure(gameState(), EnclosureId::FromUnderlying(7)).has_value());
}

TEST_F(ZooEnclosureSummary, ListsItsAnimalsAndStock)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });
    auto* a = spawnAnimal({ 5, 5 }, pen);
    auto* b = spawnAnimal({ 6, 6 }, pen);
    spawnAnimal({ 12, 12 }, EnclosureId::GetNull()); // unhoused: belongs to no enclosure
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    a->welfare = 200;
    b->welfare = 101;
    GetZooState(gameState()).enclosures.addFood(pen, 5);

    const auto summary = SummariseEnclosure(gameState(), pen);

    ASSERT_TRUE(summary.has_value());
    EXPECT_EQ(summary->id, pen);
    EXPECT_EQ(summary->tileCount, 16u);
    EXPECT_EQ(summary->animals, (std::vector<EntityId>{ a->id, b->id }));
    EXPECT_EQ(summary->foodStock, 5);
    ASSERT_TRUE(summary->meanWelfare.has_value());
    EXPECT_EQ(*summary->meanWelfare, 150); // (200 + 101) / 2, rounded down
}

TEST_F(ZooEnclosureSummary, EmptyEnclosureHasNoMeanWelfare)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });

    const auto summary = SummariseEnclosure(gameState(), pen);

    ASSERT_TRUE(summary.has_value());
    EXPECT_TRUE(summary->animals.empty());
    EXPECT_FALSE(summary->meanWelfare.has_value());
}

TEST_F(ZooEnclosureSummary, ReportsViewsAndMeanSatisfaction)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });
    auto& registry = GetZooState(gameState()).enclosures;

    const auto before = SummariseEnclosure(gameState(), pen);
    ASSERT_TRUE(before.has_value());
    EXPECT_FALSE(before->meanViewSatisfaction.has_value());

    registry.recordView(pen, 10);
    registry.recordView(pen, 21);
    const auto summary = SummariseEnclosure(gameState(), pen);

    ASSERT_TRUE(summary.has_value());
    EXPECT_EQ(summary->views, 2u);
    ASSERT_TRUE(summary->meanViewSatisfaction.has_value());
    EXPECT_EQ(*summary->meanViewSatisfaction, 15);
}

TEST_F(ZooEnclosureSummary, ViewCentreIsOnAnEnclosureTileAtGroundHeight)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });

    const auto summary = SummariseEnclosure(gameState(), pen);
    ASSERT_TRUE(summary.has_value());

    const auto centreTile = TileCoordsXY(CoordsXY{ summary->viewCentre.x, summary->viewCentre.y });
    const auto& tiles = enclosure(pen)->tiles;
    EXPECT_NE(std::find(tiles.begin(), tiles.end(), centreTile), tiles.end());
    // The 4x4 pen spans tiles 4..7, so its centroid falls on the corner shared by 5,5 and 6,6.
    EXPECT_EQ(CoordsXY(summary->viewCentre.x, summary->viewCentre.y), (CoordsXY{ 6 * 32, 6 * 32 }));
    EXPECT_EQ(summary->viewCentre.z, tileCentre(centreTile).z);
}

TEST_F(ZooEnclosureSummary, ReportsHabitatAgainstWhatItsAnimalsWant)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });
    ASSERT_NE(spawnAnimal({ 5, 5 }, pen), nullptr);
    auto result = ScriptedParkBuilder(gameState(), *context)
                      .scenery({ 7, 7 }, kTroughObject)
                      .scenery({ 4, 7 }, kEnrichmentLogObject)
                      .finish();
    ASSERT_TRUE(result.success) << result.error;
    tick(1); // the scenery actions marked the zoo dirty; this tick rescans the habitat

    const auto summary = SummariseEnclosure(gameState(), pen);

    ASSERT_TRUE(summary.has_value());
    EXPECT_EQ(summary->waterSources, 1u);
    EXPECT_EQ(summary->enrichmentItems, 1u);
    // Capybara object: 4 tiles per animal, 1 enrichment item.
    EXPECT_EQ(summary->spacePerAnimalWanted, 4);
    EXPECT_EQ(summary->enrichmentWanted, 1);
}

TEST_F(ZooEnclosureSummary, EmptyEnclosureWantsNothing)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });

    const auto summary = SummariseEnclosure(gameState(), pen);

    ASSERT_TRUE(summary.has_value());
    EXPECT_EQ(summary->waterSources, 0u);
    EXPECT_EQ(summary->spacePerAnimalWanted, 0);
    EXPECT_EQ(summary->enrichmentWanted, 0);
}

// M9: how many animals the pen holds before it is crowded (D-1905), how many are young, and whether breeding is on.
TEST_F(ZooEnclosureSummary, CapacityAndJuveniles)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });

    auto summary = SummariseEnclosure(gameState(), pen);
    ASSERT_TRUE(summary.has_value());
    EXPECT_EQ(summary->capacity, 16u) << "an empty pen: every tile, as with no space need";
    EXPECT_EQ(summary->juveniles, 0u);
    EXPECT_TRUE(summary->breedingAllowed);

    auto* adult = spawnAnimal({ 5, 5 }, pen);
    auto* young = spawnAnimal({ 6, 6 }, pen);
    ASSERT_NE(adult, nullptr);
    ASSERT_NE(young, nullptr);
    adult->ageDays = 200;
    adult->lifespanDays = 500;
    young->ageDays = 2;
    young->lifespanDays = 500;
    GetZooState(gameState()).enclosures.setBreedingAllowed(pen, false);

    summary = SummariseEnclosure(gameState(), pen);
    ASSERT_TRUE(summary.has_value());
    EXPECT_EQ(summary->capacity, 4u) << "16 tiles at 4 per capybara";
    EXPECT_EQ(summary->juveniles, 1u);
    EXPECT_FALSE(summary->breedingAllowed);
}

// M11 (D-2115): "Water: 2 troughs, lowest 50 %", from each trough's level (D-2105); dry troughs still count.
TEST_F(ZooEnclosureSummary, TroughLevels)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });
    ASSERT_NE(spawnAnimal({ 5, 5 }, pen), nullptr); // an enclosure with no animals is dropped on the rescan
    const auto bare = SummariseEnclosure(gameState(), pen);
    ASSERT_TRUE(bare.has_value());
    EXPECT_EQ(bare->troughs, 0u);
    EXPECT_FALSE(bare->lowestTroughPercent.has_value());

    auto result = ScriptedParkBuilder(gameState(), *context)
                      .scenery({ 7, 7 }, kTroughObject)
                      .scenery({ 6, 7 }, kTroughObject)
                      .finish();
    ASSERT_TRUE(result.success) << result.error;
    tick(1); // the scenery actions marked the zoo dirty; this tick rescans the habitat and the trough levels

    auto& levels = GetZooState(gameState()).troughLevels;
    ASSERT_EQ(levels.size(), 2u);
    auto full = SummariseEnclosure(gameState(), pen);
    ASSERT_TRUE(full.has_value());
    EXPECT_EQ(full->troughs, 2u);
    EXPECT_EQ(full->lowestTroughPercent, std::optional<uint8_t>(100));

    levels[1].level = kTroughCapacityDrinks / 2;
    EXPECT_EQ(SummariseEnclosure(gameState(), pen)->lowestTroughPercent, std::optional<uint8_t>(50));

    levels[0].level = 0;
    const auto dry = SummariseEnclosure(gameState(), pen);
    EXPECT_EQ(dry->troughs, 2u) << "a dry trough is still a trough";
    EXPECT_EQ(dry->lowestTroughPercent, std::optional<uint8_t>(0));
}
