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

#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/scenery/WallPlaceAction.h>
#include <openrct2/actions/scenery/WallRemoveAction.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/Slope.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/world/tile_element/WallElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    EnclosureId Id(uint16_t value)
    {
        return EnclosureId::FromUnderlying(value);
    }
} // namespace

TEST(ZooEnclosureRegistry, CreateForRegionAssignsSequentialIds)
{
    FakeEnclosureMapView view(16, 8);
    view.fenceRect({ 1, 2 }, { 3, 4 }).fenceRect({ 6, 2 }, { 8, 4 }).fenceRect({ 11, 2 }, { 13, 4 });
    EnclosureRegistry registry;

    EXPECT_EQ(registry.createForRegion(view, { 2, 3 }), Id(0));
    EXPECT_EQ(registry.createForRegion(view, { 7, 3 }), Id(1));
    // A tile of an existing enclosure returns that enclosure instead of a new one.
    EXPECT_EQ(registry.createForRegion(view, { 8, 4 }), Id(1));
    // Open land is not an enclosure and does not use up an id.
    EXPECT_EQ(registry.createForRegion(view, { 5, 6 }), std::nullopt);
    EXPECT_EQ(registry.createForRegion(view, { 12, 3 }), Id(2));

    ASSERT_EQ(registry.all().size(), 3u);
    EXPECT_EQ(registry.get(Id(1))->tiles.size(), 9u);
    EXPECT_EQ(registry.findByTile({ 13, 4 }), Id(2));
    EXPECT_EQ(registry.findByTile({ 5, 6 }), std::nullopt);
}

TEST(ZooEnclosureRegistry, SplitKeepsIdOnLargest)
{
    FakeEnclosureMapView view(12, 8);
    view.fenceRect({ 2, 2 }, { 7, 4 });
    EnclosureRegistry registry;
    ASSERT_EQ(registry.createForRegion(view, { 2, 3 }), Id(0));

    // Divider between x=3 and x=4: west part 2x3, east part 4x3.
    for (int32_t y = 2; y <= 4; y++)
        view.wall({ 3, y }, kEast);
    const std::vector<Occupant> occupants = { { Id(0), { 2, 3 } }, { Id(0), { 6, 3 } } };
    auto assignment = registry.recompute(view, occupants);

    ASSERT_EQ(registry.all().size(), 2u);
    EXPECT_EQ(registry.get(Id(0))->tiles.size(), 12u);
    EXPECT_EQ(registry.get(Id(1))->tiles.size(), 6u);
    EXPECT_EQ(assignment, (std::vector<EnclosureId>{ Id(1), Id(0) }));
}

TEST(ZooEnclosureRegistry, MergeKeepsLowestId)
{
    FakeEnclosureMapView divided(12, 8);
    divided.fenceRect({ 2, 2 }, { 7, 4 });
    for (int32_t y = 2; y <= 4; y++)
        divided.wall({ 4, y }, kEast);
    EnclosureRegistry registry;
    ASSERT_EQ(registry.createForRegion(divided, { 2, 3 }), Id(0));
    ASSERT_EQ(registry.createForRegion(divided, { 7, 3 }), Id(1));

    FakeEnclosureMapView merged(12, 8);
    merged.fenceRect({ 2, 2 }, { 7, 4 });
    // Occupants listed east first: identity must not depend on occupant order.
    const std::vector<Occupant> occupants = { { Id(1), { 7, 3 } }, { Id(0), { 2, 3 } } };
    auto assignment = registry.recompute(merged, occupants);

    ASSERT_EQ(registry.all().size(), 1u);
    EXPECT_EQ(registry.all()[0].id, Id(0));
    EXPECT_EQ(registry.all()[0].tiles.size(), 18u);
    EXPECT_EQ(assignment, (std::vector<EnclosureId>{ Id(0), Id(0) }));
}

TEST(ZooEnclosureRegistry, OpenedOrEmptyEnclosuresDissolve)
{
    FakeEnclosureMapView view(12, 8);
    view.fenceRect({ 1, 1 }, { 3, 3 }).fenceRect({ 6, 1 }, { 8, 3 });
    EnclosureRegistry registry;
    ASSERT_EQ(registry.createForRegion(view, { 2, 2 }), Id(0));
    ASSERT_EQ(registry.createForRegion(view, { 7, 2 }), Id(1));

    // Enclosure 0 keeps an occupant but its region is opened; enclosure 1 has none.
    FakeEnclosureMapView opened(12, 8);
    opened.fenceRect({ 6, 1 }, { 8, 3 });
    const std::vector<Occupant> occupants = { { Id(0), { 2, 2 } } };
    auto assignment = registry.recompute(opened, occupants);

    EXPECT_TRUE(registry.all().empty());
    ASSERT_EQ(assignment.size(), 1u);
    EXPECT_TRUE(assignment[0].IsNull());
}

TEST(ZooEnclosureRegistry, IdsWrapSkippingNullAndLiveIds)
{
    FakeEnclosureMapView view(8, 3);
    view.fenceRect({ 1, 1 }, { 1, 1 }).fenceRect({ 3, 1 }, { 3, 1 }).fenceRect({ 5, 1 }, { 5, 1 });
    auto live = DetectRegion(view, { 1, 1 });
    ASSERT_TRUE(live.enclosed);
    std::vector<Enclosure> saved{ { Id(0), live.tiles, live.viewEdges, std::nullopt, 0, {}, {} } };
    EnclosureRegistry registry(std::move(saved), 0xFFFE);

    EXPECT_EQ(registry.createForRegion(view, { 3, 1 }), Id(0xFFFE));
    // The counter wraps past 0xFFFF (the null id) and 0 (still live).
    EXPECT_EQ(registry.createForRegion(view, { 5, 1 }), Id(1));
    // Kept in id order (saves require it, lookups rely on it).
    std::vector<uint16_t> ids;
    for (const auto& enclosure : registry.all())
        ids.push_back(enclosure.id.ToUnderlying());
    EXPECT_EQ(ids, (std::vector<uint16_t>{ 0, 1, 0xFFFE }));
    EXPECT_NE(registry.get(Id(1)), nullptr);
}

TEST(ZooEnclosureRegistry, AllocationGivesUpWhenEveryIdIsLive)
{
    // Only a corrupt save can get here (live enclosures are capped at kMaxAnimalsInPark), but
    // the id search must still end: every non-null id is taken.
    FakeEnclosureMapView view(4, 3);
    view.fenceRect({ 1, 1 }, { 1, 1 });
    std::vector<Enclosure> saved;
    for (uint32_t id = 0; id < 0xFFFF; id++)
        saved.push_back({ Id(static_cast<uint16_t>(id)), {}, {}, std::nullopt, 0, {}, {} });
    EnclosureRegistry registry(std::move(saved), 0);

    EXPECT_EQ(registry.createForRegion(view, { 1, 1 }), std::nullopt);
    const std::vector<Occupant> unclaimed = { { EnclosureId::GetNull(), { 1, 1 } } };
    const auto assignment = registry.recompute(view, unclaimed);
    ASSERT_EQ(assignment.size(), 1u);
    EXPECT_TRUE(assignment[0].IsNull()) << "no id left, so the animal stays unhoused";
    for (const auto& enclosure : registry.all())
        EXPECT_FALSE(enclosure.id.IsNull());
}

TEST(ZooEnclosureRegistry, FeedPointIsViewEdgeClosestToCentroid)
{
    // 4x3 region (x 4..7, y 4..6): centroid (5.5, 5). Path tiles (5,3) and (5,7) tie at
    // squared distance 4.25; (8,5) is 6.25.
    FakeEnclosureMapView view(16, 12);
    view.fenceRect({ 4, 4 }, { 7, 6 });
    for (int32_t x = 3; x <= 8; x++)
        view.path({ x, 3 });
    view.path({ 8, 5 }).path({ 5, 7 }).path({ 6, 7 });
    EnclosureRegistry registry;
    const auto id = registry.createForRegion(view, { 5, 5 });
    ASSERT_TRUE(id.has_value());

    const auto& feedPoint = registry.get(*id)->feedPoint;
    ASSERT_TRUE(feedPoint.has_value());
    // Ties go to the first view edge in sorted order (the y = 3 row first). The edge points
    // from the path tile into the enclosure (+y).
    EXPECT_EQ(TileCoordsXY(feedPoint->pathTile), TileCoordsXY(5, 3));
    EXPECT_EQ(feedPoint->edge, kNorth);

    // Without the y = 3 row, (5,7) wins although (8,5) sorts first.
    FakeEnclosureMapView fewerPaths(16, 12);
    fewerPaths.fenceRect({ 4, 4 }, { 7, 6 });
    fewerPaths.path({ 8, 5 }).path({ 5, 7 }).path({ 6, 7 });
    EnclosureRegistry other;
    const auto otherId = other.createForRegion(fewerPaths, { 5, 5 });
    ASSERT_TRUE(other.get(*otherId)->feedPoint.has_value());
    EXPECT_EQ(TileCoordsXY(other.get(*otherId)->feedPoint->pathTile), TileCoordsXY(5, 7));

    // No adjacent path: no feed point.
    FakeEnclosureMapView noPath(16, 12);
    noPath.fenceRect({ 4, 4 }, { 7, 6 });
    EnclosureRegistry none;
    const auto noneId = none.createForRegion(noPath, { 5, 5 });
    EXPECT_FALSE(none.get(*noneId)->feedPoint.has_value());
}

TEST(ZooEnclosureRegistry, FoodStockFollowsEnclosureIdentity)
{
    FakeEnclosureMapView view(12, 8);
    view.fenceRect({ 2, 2 }, { 7, 4 });
    EnclosureRegistry registry;
    ASSERT_EQ(registry.createForRegion(view, { 2, 3 }), Id(0));
    registry.addFood(Id(0), 5);
    EXPECT_EQ(registry.get(Id(0))->foodStock, 5);

    // Split: the part keeping the id keeps the stock; the new enclosure starts empty.
    for (int32_t y = 2; y <= 4; y++)
        view.wall({ 3, y }, kEast);
    const std::vector<Occupant> split = { { Id(0), { 2, 3 } }, { Id(0), { 6, 3 } } };
    registry.recompute(view, split);
    EXPECT_EQ(registry.get(Id(0))->foodStock, 5);
    EXPECT_EQ(registry.get(Id(1))->foodStock, 0);

    // Merge: the surviving (lowest) id receives the absorbed enclosure's stock.
    registry.addFood(Id(1), 3);
    FakeEnclosureMapView merged(12, 8);
    merged.fenceRect({ 2, 2 }, { 7, 4 });
    const std::vector<Occupant> both = { { Id(1), { 6, 3 } }, { Id(0), { 2, 3 } } };
    registry.recompute(merged, both);
    ASSERT_EQ(registry.all().size(), 1u);
    EXPECT_EQ(registry.get(Id(0))->foodStock, 8);

    // Eating takes one ration at a time and never goes below zero.
    for (int32_t i = 0; i < 8; i++)
        EXPECT_TRUE(registry.consumeFood(Id(0)));
    EXPECT_FALSE(registry.consumeFood(Id(0)));
    EXPECT_EQ(registry.get(Id(0))->foodStock, 0);
    EXPECT_FALSE(registry.consumeFood(Id(7)));
}

class ZooEnclosureMap : public ZooTestFixture
{
protected:
    void buildFencedPark()
    {
        auto result = ScriptedParkBuilder(gameState(), *context)
                          .map(16, 16)
                          .flatLand(14)
                          .ownAll()
                          .fenceRect({ 4, 4 }, { 6, 6 })
                          .pathLine({ 3, 3 }, { 7, 3 })
                          .pathLine({ 3, 5 }, { 3, 5 })
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
    }
};

TEST_F(ZooEnclosureMap, AdapterMatchesFakeForSameLayout)
{
    buildFencedPark();
    FakeEnclosureMapView fake(16, 16);
    fake.fenceRect({ 4, 4 }, { 6, 6 });
    for (int32_t x = 3; x <= 7; x++)
        fake.path({ x, 3 });
    fake.path({ 3, 5 });

    EnclosureMapView real;
    auto fromReal = DetectRegion(real, { 5, 5 });
    auto fromFake = DetectRegion(fake, { 5, 5 });

    ASSERT_TRUE(fromReal.enclosed);
    EXPECT_EQ(fromReal, fromFake);
    // Open land outside the fence runs into the map edge on both.
    EXPECT_EQ(DetectRegion(real, { 10, 10 }).reason, RegionReason::leak);
    EXPECT_EQ(DetectRegion(real, { 3, 5 }).reason, RegionReason::pathInside);
}

TEST_F(ZooEnclosureMap, FenceOnRidgeBlocks)
{
    auto built = ScriptedParkBuilder(gameState(), *context).map(16, 16).flatLand(14).ownAll().fenceRect({ 3, 4 }, { 8, 6 }).finish();
    ASSERT_TRUE(built.success) << built.error;
    const auto ground = MapGetSurfaceElementAt(TileCoordsXY{ 5, 5 })->getBaseZ();
    constexpr int32_t kLandStep = 2 * kCoordsZStep;

    // Ridge between x = 5 and x = 6: (5,y) rises toward +x, (6,y) toward -x.
    for (int32_t y = 4; y <= 6; y++)
    {
        MapGetSurfaceElementAt(TileCoordsXY{ 5, y })->setSlope(kTileSlopeNESideUp);
        MapGetSurfaceElementAt(TileCoordsXY{ 6, y })->setSlope(kTileSlopeSWSideUp);
    }
    // A steep corner elsewhere: three corners up and the east one two steps up.
    MapGetSurfaceElementAt(TileCoordsXY{ 12, 12 })->setSlope(kTileSlopeWCornerDown | kTileSlopeDiagonalFlag);

    EnclosureMapView real;
    EXPECT_EQ(real.edgeTopZ({ 5, 5 }, kEast), ground + kLandStep);
    EXPECT_EQ(real.edgeTopZ({ 6, 5 }, kWest), ground + kLandStep);
    EXPECT_EQ(real.edgeTopZ({ 5, 5 }, kWest), ground);
    EXPECT_EQ(real.edgeTopZ({ 5, 5 }, kNorth), ground + kLandStep); // one corner up
    EXPECT_EQ(real.edgeTopZ({ 12, 12 }, kEast), ground + 2 * kLandStep);
    EXPECT_EQ(real.edgeTopZ({ 12, 12 }, kWest), ground + kLandStep);

    // Fence the ridge the way the scenery tool does (z = 0: the action picks the height).
    const auto wallIndex = context->GetObjectManager().GetLoadedObjectEntryIndex(ScriptedParkBuilder::kDefaultFenceObject);
    gInUpdateCode = true;
    for (int32_t y = 4; y <= 6; y++)
    {
        const GameActions::WallPlaceAction place(
            wallIndex, { TileCoordsXY{ 5, y }.toCoordsXY(), 0 }, kEast, Drawing::Colour::black, Drawing::Colour::black,
            Drawing::Colour::black);
        ASSERT_EQ(GameActions::Execute(&place, gameState()).error, GameActions::Status::ok) << "y " << y;
    }
    gInUpdateCode = false;
    const auto* ridgeWall = MapGetWallElementAt(CoordsXYZD{ TileCoordsXY{ 5, 5 }.toCoordsXY(), ground + kLandStep, kEast });
    ASSERT_NE(ridgeWall, nullptr) << "the game places a ridge wall one land step above the surface";

    const auto result = DetectRegion(real, { 4, 5 });
    ASSERT_TRUE(result.enclosed);
    EXPECT_EQ(result.tiles.size(), 9u); // x 3..5, y 4..6: the far side of the ridge stays out
    EXPECT_FALSE(std::binary_search(result.tiles.begin(), result.tiles.end(), TileCoordsXY{ 6, 5 }, TileOrder{}));
}

TEST_F(ZooEnclosureMap, RemovingFenceDissolvesEnclosure)
{
    buildFencedPark();
    auto& zoo = GetZooState(gameState());
    ASSERT_EQ(zoo.enclosures.createForRegion(EnclosureMapView{}, { 5, 5 }), Id(0));
    // Enclosures live while an animal occupies them (D-102).
    auto& objectManager = context->GetObjectManager();
    ASSERT_NE(objectManager.LoadObject(kCapybaraObjectId), nullptr);
    const auto centre = TileCoordsXY{ 5, 5 }.toCoordsXY().toTileCentre();
    auto* animal = Animal::create(
        gameState(), { centre, TileElementHeight(centre) }, objectManager.GetLoadedObjectEntryIndex(kCapybaraObjectId), Id(0));
    ASSERT_NE(animal, nullptr);
    const auto animalId = animal->id;

    // A tick with no map change keeps it.
    tick(1);
    ASSERT_EQ(GetZooState(gameState()).enclosures.all().size(), 1u);

    const auto z = MapGetSurfaceElementAt(TileCoordsXY{ 6, 5 })->getBaseZ();
    const GameActions::WallRemoveAction removeWall({ TileCoordsXY{ 6, 5 }.toCoordsXY(), z, kEast });
    gInUpdateCode = true;
    auto result = GameActions::Execute(&removeWall, gameState());
    gInUpdateCode = false;
    ASSERT_EQ(result.error, GameActions::Status::ok);

    tick(1);
    EXPECT_TRUE(GetZooState(gameState()).enclosures.all().empty());
    EXPECT_TRUE(gameState().entities.getEntity<Animal>(animalId)->enclosure.IsNull());
}
