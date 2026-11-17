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
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/entity/Animal.h>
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
