/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3590: "the zookeepers just walk over the water, animals might need a swim animation too." Per-tick traces of
// keepers and animals against the map's water (WaterWalkTrace.h): keepers never stand on a flooded tile, a species with
// no swim gait stays out of the water and drinks from its edge, a swimmer swims on any flooded tile, a wader keeps out
// of the deep.

#include "AnimalMotionInvariants.h"
#include "FakeEnclosureMapView.h"
#include "WaterWalkTrace.h"
#include "ZooExhibitFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/AnimalRoute.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/staff/PenVisit.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <set>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // A species with no swim gait and no wading, for the dry-walker fixtures (the capybara swims since D-3610): the
    // meerkat, small and kept in by the same fence as the capybara (the zebra needs a stronger one and escapes).
    constexpr std::string_view kDryWalkerId = "zoo.animal.meerkat";
} // namespace

TEST(ZooWaterTrace, ASyntheticTraceOnWaterBreaksTheCheck)
{
    const auto at = [](uint32_t tick, int32_t depth) {
        return WaterSample{ tick, { 100 + static_cast<int32_t>(tick), 40, 0 }, depth, true };
    };
    const WaterTrace dry{ at(0, 0), at(1, 0), at(2, 0) };
    EXPECT_TRUE(WaterViolations(dry, Footing::dry).empty());

    const WaterTrace shallow{ at(0, 0), at(1, 16), at(2, 0) };
    EXPECT_EQ(WaterViolations(shallow, Footing::dry).size(), 1u) << "a keeper on a pond tile";
    EXPECT_TRUE(WaterViolations(shallow, Footing::shallow).empty()) << "a wader in the shallows";

    const WaterTrace deep{ at(0, 0), at(1, kDeepWaterDepthZ), at(2, 0) };
    EXPECT_EQ(WaterViolations(deep, Footing::shallow).size(), 1u) << "a wader in the deep";
    EXPECT_TRUE(WaterViolations(deep, Footing::any).empty());

    auto hidden = shallow;
    hidden[1].visible = false;
    EXPECT_TRUE(WaterViolations(hidden, Footing::dry).empty()) << "a hidden sample has no tile to stand on";

    auto onTrough = dry;
    onTrough[1].onTrough = true;
    EXPECT_EQ(TroughViolations(onTrough).size(), 1u) << "standing on a trough tile";
    EXPECT_TRUE(TroughViolations(dry).empty());
    EXPECT_EQ(FromFirstOffTrough(onTrough).size(), 3u);
    onTrough[0].onTrough = true;
    EXPECT_EQ(FromFirstOffTrough(onTrough).size(), 1u) << "the trace starts at the first tick off the trough";
}

// D-3610 (game-presentation rules: no teleports): an entity seen, then gone, then seen again within a second is a
// flicker, wherever it happens; the land/water edge is where a swimmer would show one.
TEST(ZooWaterTrace, AShortGapInVisibilityIsAFlicker)
{
    const auto at = [](uint32_t tick, bool visible) {
        return WaterSample{ tick, { 100 + static_cast<int32_t>(tick), 40, 0 }, 0, visible };
    };
    WaterTrace steady;
    for (uint32_t t = 0; t < 10; t++)
        steady.push_back(at(t, true));
    EXPECT_TRUE(FlickerViolations(steady).empty());

    auto blink = steady;
    blink[4].visible = false;
    blink[5].visible = false;
    EXPECT_EQ(FlickerViolations(blink).size(), 1u) << "visible, hidden for two ticks, visible again";

    auto leaves = steady;
    for (uint32_t t = 6; t < 10; t++)
        leaves[t].visible = false;
    EXPECT_TRUE(FlickerViolations(leaves).empty()) << "hidden to the end is not a flicker (it left the map)";

    WaterTrace away;
    away.push_back(at(0, true));
    for (uint32_t t = 1; t <= kFlickerWindowTicks + 1; t++)
        away.push_back(at(t, false));
    away.push_back(at(kFlickerWindowTicks + 2, true));
    EXPECT_TRUE(FlickerViolations(away).empty()) << "hidden for longer than the window is not a flicker";
}

// Routing against a fake map: a 5 x 3 pen (x 4..8, y 4..6) with a band of shallow pond across x = 6 for y 4..5, so the
// only dry way from west to east is the bottom row.
namespace
{
    struct PondPen
    {
        FakeEnclosureMapView view{ 16, 16 };
        EnclosureRegistry registry;
        EnclosureId id;

        explicit PondPen(int32_t depth = 16)
        {
            view.fenceRect({ 4, 4 }, { 8, 6 });
            id = *registry.createForRegion(view, { 4, 4 });
            for (int32_t y = 4; y <= 5; y++)
                view.water({ 6, y }, depth);
        }

        const Enclosure& pen() const
        {
            return *registry.get(id);
        }

        // Walks the route from `from` to `goal`; the tiles stepped on, empty if it ever has no step.
        std::vector<TileCoordsXY> walk(TileCoordsXY from, TileCoordsXY goal, WaterAccess access, TileCoordsXY* end = nullptr) const
        {
            std::vector<TileCoordsXY> tiles;
            auto at = from;
            while (at != goal && tiles.size() < 40)
            {
                const auto step = NextStepToward(pen(), view, at, goal, access);
                if (!step.has_value())
                    break;
                at = at + TileCoordsXY{ CoordsDirectionDelta[*step] };
                tiles.push_back(at);
            }
            if (end != nullptr)
                *end = at;
            return tiles;
        }
    };
} // namespace

TEST(ZooWaterRoute, RefusalByAccess)
{
    EXPECT_TRUE(WaterRefuses(WaterAccess::dry, 1));
    EXPECT_FALSE(WaterRefuses(WaterAccess::dry, 0));
    EXPECT_FALSE(WaterRefuses(WaterAccess::wade, kDeepWaterDepthZ - 1));
    EXPECT_TRUE(WaterRefuses(WaterAccess::wade, kDeepWaterDepthZ));
    EXPECT_FALSE(WaterRefuses(WaterAccess::swim, 10 * kDeepWaterDepthZ));
}

TEST(ZooWaterRoute, ADryWalkerGoesRoundThePondAndASwimmerAcrossIt)
{
    const PondPen pond;
    const auto dry = pond.walk({ 5, 4 }, { 7, 4 }, WaterAccess::dry);
    ASSERT_FALSE(dry.empty());
    EXPECT_EQ(dry.back(), TileCoordsXY(7, 4));
    for (const auto& tile : dry)
        EXPECT_EQ(pond.view.contents(tile).waterDepth, 0) << tile.x << "," << tile.y;
    EXPECT_EQ(pond.walk({ 5, 4 }, { 7, 4 }, WaterAccess::swim).size(), 2u) << "straight through, as before";
    EXPECT_EQ(pond.walk({ 5, 4 }, { 7, 4 }, WaterAccess::wade).size(), 2u) << "a wader crosses the shallows";
}

TEST(ZooWaterRoute, AWaderKeepsOutOfTheDeepEnd)
{
    const PondPen pond(kDeepWaterDepthZ);
    const auto route = pond.walk({ 5, 4 }, { 7, 4 }, WaterAccess::wade);
    ASSERT_FALSE(route.empty());
    for (const auto& tile : route)
        EXPECT_LT(pond.view.contents(tile).waterDepth, kDeepWaterDepthZ);
}

TEST(ZooWaterRoute, AGoalInTheWaterIsMetFromTheBankForADryWalker)
{
    const PondPen pond;
    TileCoordsXY end{};
    const auto route = pond.walk({ 4, 4 }, { 6, 4 }, WaterAccess::dry, &end);
    EXPECT_EQ(end, TileCoordsXY(5, 4)) << "it stops on the dry tile beside the goal";
    EXPECT_EQ(route.size(), 1u);
    EXPECT_FALSE(NextStepToward(pond.pen(), pond.view, { 5, 4 }, { 6, 4 }, WaterAccess::dry).has_value())
        << "and has nothing further to do there";
}

TEST(ZooWaterRoute, APondRingWallsOffAnIslandFromADryWalker)
{
    FakeEnclosureMapView view(16, 16);
    view.fenceRect({ 4, 4 }, { 8, 8 });
    EnclosureRegistry registry;
    const auto id = registry.createForRegion(view, { 4, 4 });
    ASSERT_TRUE(id.has_value());
    for (int32_t y = 5; y <= 7; y++)
        for (int32_t x = 5; x <= 7; x++)
            if (TileCoordsXY{ x, y } != TileCoordsXY{ 6, 6 })
                view.water({ x, y }, 16);
    const auto& pen = *registry.get(*id);
    EXPECT_FALSE(NextStepToward(pen, view, { 4, 4 }, { 6, 6 }, WaterAccess::dry).has_value());
    EXPECT_TRUE(NextStepToward(pen, view, { 4, 4 }, { 6, 6 }, WaterAccess::swim).has_value());
    const auto reached = ReachableTiles(pen, view, { { 4, 4 } }, WaterAccess::dry);
    EXPECT_TRUE(std::binary_search(reached.begin(), reached.end(), TileCoordsXY{ 4, 8 }, TileOrder{}));
    EXPECT_FALSE(std::binary_search(reached.begin(), reached.end(), TileCoordsXY{ 6, 6 }, TileOrder{}));
    EXPECT_EQ(ReachableTiles(pen, view, { { 4, 4 } }, WaterAccess::swim).size(), pen.tiles.size());
}

namespace
{
    constexpr std::string_view kGateWall = "zoo.wall.fence_gate";
    constexpr TileCoordsXY kPenMin{ 4, 4 };
    constexpr TileCoordsXY kPenMax{ 11, 8 };
    constexpr TileCoordsXY kIsland{ 8, 6 };
    constexpr TileCoordsXY kGateInside{ 6, 4 };
    constexpr uint32_t kVisitTicks = 6000;

    bool InPen(const TileCoordsXY& tile)
    {
        return tile.x >= kPenMin.x && tile.x <= kPenMax.x && tile.y >= kPenMin.y && tile.y <= kPenMax.y;
    }
} // namespace

// A pen 4..11 x 4..8 with its gate on the north fence at (6,4) and a ring of shallow pond round the island at (8,6),
// where one dung pile lies. `bridge` leaves the island's south neighbour (8,7) dry, so the pile can be reached round
// the pond by the south of the pen; without it the water walls the pile off. (A wall cannot stand on a flooded tile,
// so the pond stays off the pen's boundary rows.)
class ZooKeeperWater : public ZooAnimalFixture
{
protected:
    EntityId keeperId = EntityId::GetNull();
    EntityId pile = EntityId::GetNull(); // the one pile dropped on the far side of the pond

    void build(bool bridge)
    {
        Zoo::ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll().pathLine({ 3, 3 }, { 10, 3 });
        // Digging a pond removes the walls on its tile, so the ponds go in before the fence.
        for (int32_t y = 5; y <= 7; y++)
            for (int32_t x = 7; x <= 9; x++)
                if (TileCoordsXY{ x, y } != kIsland && !(bridge && TileCoordsXY{ x, y } == TileCoordsXY{ 8, 7 }))
                    builder.pond({ x, y });
        builder.fenceRect(kPenMin, kPenMax, kSteelFenceId);
        builder.removeFence(kGateInside, 3).fence(kGateInside, 3, kGateWall);
        builder.animal({ 5, 8 }, "zoo.animal.meerkat"); // a pen with nobody in it is not registered
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
        GameActions::StaffHireNewAction hire(false, StaffType::zookeeper, kObjectEntryIndexNull, 0);
        gInUpdateCode = true;
        const auto hired = GameActions::Execute(&hire, gameState());
        gInUpdateCode = false;
        ASSERT_EQ(hired.error, GameActions::Status::ok) << hired.getErrorMessage();
        keeperId = hired.getData<GameActions::StaffHireNewActionResult>().StaffEntityId;
        auto* keeper = gameState().entities.tryGetEntity<Staff>(keeperId);
        ASSERT_NE(keeper, nullptr);
        const auto at = TileCoordsXYZ(CoordsXYZ{ TileCoordsXY{ 3, 3 }.toCoordsXY(), TileElementHeight(TileCoordsXY{ 3, 3 }.toCoordsXY()) });
        ASSERT_EQ(keeper->place(at, true).error, GameActions::Status::ok);
        tick(8); // the pen is registered; piles dropped before it would go as strays
        const auto centre = kIsland.toCoordsXY().toTileCentre();
        auto* dung = Dung::create(gameState(), { centre, TileElementHeight(centre) }, capybara, 0);
        ASSERT_NE(dung, nullptr);
        pile = dung->id;
        ASSERT_EQ(GetZooState(gameState()).enclosures.all().size(), 1u);
    }

    Staff& keeper()
    {
        return *gameState().entities.getEntity<Staff>(keeperId);
    }

    // Records every tick of the keeper's visits until `ticks` have run.
    WaterTrace record(uint32_t ticks, uint32_t* entries = nullptr)
    {
        WaterTrace trace;
        trace.push_back(WaterSampleOf(0, keeper()));
        bool wasIn = false;
        for (uint32_t i = 1; i <= ticks; i++)
        {
            tick(1);
            trace.push_back(WaterSampleOf(i, keeper()));
            const bool in = InPen(TileCoordsXY{ CoordsXY{ keeper().x, keeper().y } });
            if (in && !wasIn && entries != nullptr)
                (*entries)++;
            wasIn = in;
        }
        return trace;
    }

    bool pileLeft()
    {
        return gameState().entities.getEntity<Dung>(pile) != nullptr;
    }
};

TEST_F(ZooKeeperWater, KeeperGoesRoundThePondToTheDung)
{
    build(true);
    ASSERT_TRUE(pileLeft());
    ASSERT_NE(gameState().entities.getEntity<Dung>(pile), nullptr);
    tick(2);
    ASSERT_TRUE(pileLeft()) << "the pile is in a registered pen";
    uint32_t entries = 0;
    const auto trace = record(kVisitTicks, &entries);
    EXPECT_EQ(FirstOf(WaterViolations(trace, Footing::dry)), "") << "the keeper never stands on a pond tile";
    EXPECT_GE(entries, 1u) << "it went in";
    EXPECT_FALSE(pileLeft()) << "and reached the pile round the end of the pond";
}

TEST_F(ZooKeeperWater, KeeperLeavesWithoutWadingWhenThePondWallsTheDungOff)
{
    build(false);
    WaterTrace trace;
    trace.push_back(WaterSampleOf(0, keeper()));
    // The first visit only: in, give up on the pile the pond walls off, and out. The pen's meerkat drops piles of its own
    // as the days pass, and the keeper rightly comes back for those, so where it is at some later tick says nothing.
    bool visited = false;
    uint32_t ticks = 0;
    while (ticks++ < kVisitTicks && !(visited && keeper().state != PeepState::tendingEnclosure))
    {
        tick(1);
        trace.push_back(WaterSampleOf(ticks, keeper()));
        visited = visited || keeper().state == PeepState::tendingEnclosure;
    }
    EXPECT_EQ(FirstOf(WaterViolations(trace, Footing::dry)), "") << "the keeper never stands on a pond tile";
    EXPECT_TRUE(visited) << "the keeper went in";
    EXPECT_NE(keeper().state, PeepState::tendingEnclosure) << "the keeper gave up and walked out";
    EXPECT_TRUE(pileLeft()) << "the pile it could not reach is still there";
}

// The pile the pond walls off is the nearest one to the gate, but a keeper must not let it hide the piles it can reach:
// it cleans those, and leaves the island's alone. (Found when a meerkat's own pile at (5,8) was never cleaned.)
TEST_F(ZooKeeperWater, KeeperCleansTheReachablePileEvenWhenTheWalledOffOneIsNearer)
{
    build(false);
    constexpr TileCoordsXY kReachable{ 5, 8 }; // farther from the gate (6,4) than the island at (8,6)
    const auto centre = kReachable.toCoordsXY().toTileCentre();
    auto* dung = Dung::create(gameState(), { centre, TileElementHeight(centre) }, capybara, 0);
    ASSERT_NE(dung, nullptr);
    const auto reachable = dung->id;
    record(kVisitTicks);
    EXPECT_EQ(gameState().entities.getEntity<Dung>(reachable), nullptr) << "the pile it can reach was cleaned";
    EXPECT_TRUE(pileLeft()) << "and the island's is still there";
}

// A dry trough at (10,5), east of the pond: the keeper has to go round the pond to refill it, and to stand beside the
// trough, not on it. One of its neighbours, (9,5), is pond.
class ZooKeeperTrough : public ZooKeeperWater
{
protected:
    static constexpr TileCoordsXY kTroughTile{ 10, 5 };

    void buildWithDryTrough()
    {
        build(true);
        Zoo::ScriptedParkBuilder builder(gameState(), *context);
        builder.scenery(kTroughTile, "zoo.scenery_small.water_trough");
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        tick(2); // the habitat rescans and the trough registers
        for (auto& level : GetZooState(gameState()).troughLevels)
            level.level = 0;
    }

    uint8_t troughLevel()
    {
        const auto& levels = GetZooState(gameState()).troughLevels;
        return levels.empty() ? uint8_t{ 0 } : levels.front().level;
    }
};

TEST_F(ZooKeeperTrough, KeeperRefillsTheTroughFromBesideItAndNeverStandsOnIt)
{
    buildWithDryTrough();
    ASSERT_EQ(GetZooState(gameState()).troughLevels.size(), 1u);
    ASSERT_EQ(troughLevel(), 0);
    const auto trace = record(kVisitTicks);
    EXPECT_EQ(FirstOf(TroughViolations(trace)), "") << "the keeper never stands on the trough";
    EXPECT_EQ(FirstOf(WaterViolations(trace, Footing::dry)), "") << "nor in the pond beside it";
    EXPECT_GT(troughLevel(), 0) << "it refilled the trough";
}

// A pen whose feed tile (5,4), the one beside the viewing path, holds a trough or stands in water (review of D-3595: the
// feed spot ignored both, so every species refused it and gave up every retry, never eating). The animal eats from a
// dry, trough-free tile beside it.
class ZooAnimalFeed : public ZooAnimalFixture
{
protected:
    static constexpr TileCoordsXY kFeedTile{ 5, 4 };
    EnclosureId home = EnclosureId::GetNull();
    EntityId animalId = EntityId::GetNull();

    void hungryBesideFeedTile(bool trough, bool flooded)
    {
        buildPark();
        if (trough)
        {
            Zoo::ScriptedParkBuilder builder(gameState(), *context);
            builder.scenery(kFeedTile, "zoo.scenery_small.water_trough");
            ASSERT_TRUE(builder.finish().success);
        }
        if (flooded)
        {
            auto* surface = MapGetSurfaceElementAt(kFeedTile);
            ASSERT_NE(surface, nullptr);
            surface->setWaterHeight(surface->getBaseZ() + 16);
        }
        home = encloseAround({ 6, 6 });
        ASSERT_FALSE(home.IsNull());
        ASSERT_TRUE(GetZooState(gameState()).enclosures.get(home)->feedPoint.has_value());
        const auto feed = GetZooState(gameState()).enclosures.get(home)->feedPoint;
        ASSERT_EQ(TileCoordsXY(feed->pathTile) + TileCoordsXY{ CoordsDirectionDelta[feed->edge] }, kFeedTile)
            << "the feed tile is where the fixture expects it";
        GetZooState(gameState()).enclosures.addFood(home, 500);
        // a flooded feed tile is a problem for a species that cannot swim: the meerkat (the capybara swims, D-3610)
        auto* animal = flooded ? spawnAnimal({ 6, 6 }, home, loadSpeciesObject(kDryWalkerId)) : spawnAnimal({ 6, 6 }, home);
        ASSERT_NE(animal, nullptr);
        animal->fullness = 10;
        animalId = animal->id;
    }

    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }

    // Runs until the animal is eating, recording where it stood; the trace and whether it ate.
    bool eats(WaterTrace& trace)
    {
        for (uint32_t i = 0; i < 4000; i++)
        {
            tick(1);
            trace.push_back(WaterSampleOf(i, animal()));
            if (animal().state == AnimalState::eating)
                return true;
        }
        return false;
    }
};

TEST_F(ZooAnimalFeed, AnAnimalEatsWhenATroughStandsOnTheFeedTile)
{
    hungryBesideFeedTile(true, false);
    WaterTrace trace;
    EXPECT_TRUE(eats(trace)) << "it ate from a tile beside the trough";
    EXPECT_EQ(FirstOf(TroughViolations(trace)), "");
}

TEST_F(ZooAnimalFeed, AnAnimalEatsWhenTheFeedTileIsFlooded)
{
    hungryBesideFeedTile(false, true);
    WaterTrace trace;
    EXPECT_TRUE(eats(trace)) << "it ate from a dry tile beside the water";
    EXPECT_EQ(FirstOf(WaterViolations(trace, Footing::dry)), "");
}

// A trough the keeper cannot reach (on an island ringed by pond) is not a refill job: the keeper goes on to its other
// work instead of going in for it again and again (review of D-3595).
class ZooKeeperUnreachableTrough : public ZooKeeperWater
{
protected:
    void buildWithIslandTrough()
    {
        build(false); // the pond walls the island at (8,6) off; its pile is a keeper's job only once reachable
        Zoo::ScriptedParkBuilder builder(gameState(), *context);
        builder.scenery(kIsland, "zoo.scenery_small.water_trough");
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        tick(2);
        for (auto& level : GetZooState(gameState()).troughLevels)
            level.level = 0;
        const auto centre = TileCoordsXY{ 5, 7 }.toCoordsXY().toTileCentre();
        auto* dung = Dung::create(gameState(), { centre, TileElementHeight(centre) }, capybara, 0);
        ASSERT_NE(dung, nullptr);
        nearPile = dung->id;
    }

    EntityId nearPile = EntityId::GetNull();
};

TEST_F(ZooKeeperUnreachableTrough, KeeperStillCleansAndDoesNotLoopOnTheIslandTrough)
{
    buildWithIslandTrough();
    ASSERT_EQ(GetZooState(gameState()).troughLevels.size(), 1u);
    WaterTrace trace;
    bool wentForTheTrough = false;
    for (uint32_t i = 1; i <= kVisitTicks; i++)
    {
        tick(1);
        trace.push_back(WaterSampleOf(i, keeper()));
        wentForTheTrough = wentForTheTrough
            || (keeper().state == PeepState::tendingEnclosure && PenVisit::KindOf(keeper()) == PenVisit::TaskKind::refill);
    }
    EXPECT_EQ(FirstOf(WaterViolations(trace, Footing::dry)), "");
    EXPECT_FALSE(wentForTheTrough) << "a trough no keeper can reach is no refill visit";
    EXPECT_EQ(gameState().entities.getEntity<Dung>(nearPile), nullptr) << "it cleaned the pile it could reach";
    EXPECT_NE(keeper().state, PeepState::tendingEnclosure);
}

// Animals in the M21 exhibit: a pool of `depth` land steps on x 5..8, y 5..7 (one step is a shallow pond, two is deep).
class ZooAnimalWater : public ZooExhibitFixture
{
protected:
    static constexpr uint32_t kLegTicks = 2400;
    ObjectEntryIndex speciesIndex = kObjectEntryIndexNull;
    EntityId animalId = EntityId::GetNull();

    void housed(std::string_view speciesId, const TileCoordsXY& start, uint8_t depthSteps)
    {
        buildWaterExhibit(depthSteps);
        speciesIndex = loadSpeciesObject(speciesId);
        ASSERT_NE(speciesIndex, kObjectEntryIndexNull);
        const auto pen = encloseAround(start);
        ASSERT_FALSE(pen.IsNull());
        auto* animal = spawnAnimal(start, pen, speciesIndex);
        ASSERT_NE(animal, nullptr);
        animalId = animal->id;
        tick(1);
    }

    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }

    const AnimalSpecies& species()
    {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(speciesIndex)->getSpecies();
    }

    // Sends the animal roaming to `tile`'s centre, kept fed and watered so nothing else interrupts the leg, and records
    // the presentation and the water under it every tick.
    void leg(const TileCoordsXY& tile, AnimalMotionTrace& motion, WaterTrace& water)
    {
        auto& a = animal();
        a.state = AnimalState::roaming;
        a.subState = 0;
        a.stateTimer = 0;
        a.destination = centreOf(tile);
        a.frame = 0;
        const auto start = motion.empty() ? 0u : motion.back().tick;
        if (motion.empty())
        {
            motion.push_back(SampleOf(start, a));
            water.push_back(WaterSampleOf(start, a));
        }
        for (uint32_t i = 1; i <= kLegTicks; i++)
        {
            animal().fullness = Animal::kMaxNeed;
            animal().thirst = Animal::kMaxNeed;
            tick(1);
            motion.push_back(SampleOf(start + i, animal()));
            water.push_back(WaterSampleOf(start + i, animal()));
            if (animal().state != AnimalState::roaming)
                break;
        }
    }

    // Lets a thirsty animal go and drink; records until it is drinking.
    void thirstyTrip(AnimalMotionTrace& motion, WaterTrace& water)
    {
        animal().fullness = Animal::kMaxNeed;
        animal().thirst = 0;
        motion.push_back(SampleOf(0, animal()));
        water.push_back(WaterSampleOf(0, animal()));
        for (uint32_t i = 1; i <= kLegTicks * 2 && animal().state != AnimalState::drinking; i++)
        {
            animal().fullness = Animal::kMaxNeed;
            tick(1);
            motion.push_back(SampleOf(i, animal()));
            water.push_back(WaterSampleOf(i, animal()));
        }
    }

    int32_t fastestStep()
    {
        return 2 * species().gaits.maxStepPerTick();
    }

    static bool Flooded(const AnimalMotionSample& s)
    {
        return WaterDepthAt(CoordsXY{ s.position.x, s.position.y }) > 0;
    }
};

TEST_F(ZooAnimalWater, EachSpeciesHasTheWaterAccessItsObjectDeclares)
{
    buildWaterExhibit(1);
    const auto access = [this](std::string_view id) {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(loadSpeciesObject(id))->getSpecies().waterAccess();
    };
    EXPECT_EQ(access("zoo.animal.capybara"), WaterAccess::swim) << "D-3610: the capybara swims";
    EXPECT_EQ(access("zoo.animal.zebra"), WaterAccess::dry);
    EXPECT_EQ(access("zoo.animal.flamingo"), WaterAccess::wade);
    EXPECT_EQ(access(kOtterId), WaterAccess::swim);
    EXPECT_EQ(access(kPenguinId), WaterAccess::swim);
}

// "The capybara walks across the pond": a species with no swim gait never enters a flooded tile, shallow or not. Since
// D-3610 the capybara swims, so the meerkat stands for every dry walker.
TEST_F(ZooAnimalWater, AWalkerSentAcrossAShallowPondStaysOnTheBank)
{
    housed(kDryWalkerId, { 4, 6 }, 1);
    AnimalMotionTrace motion;
    WaterTrace water;
    leg({ 8, 6 }, motion, water);
    leg({ 4, 6 }, motion, water);
    EXPECT_EQ(FirstOf(WaterViolations(water, Footing::dry)), "");
    EXPECT_EQ(FirstOf(MotionViolations(motion, { fastestStep() })), "") << "no teleports";
}

TEST_F(ZooAnimalWater, AThirstyWalkerDrinksFromTheEdgeNotFromInsideThePond)
{
    housed(kDryWalkerId, { 4, 4 }, 1);
    AnimalMotionTrace motion;
    WaterTrace water;
    thirstyTrip(motion, water);
    ASSERT_EQ(animal().state, AnimalState::drinking) << "it reached its drink point";
    EXPECT_EQ(FirstOf(WaterViolations(water, Footing::dry)), "");
    EXPECT_EQ(FirstOf(MotionViolations(motion, { fastestStep() })), "");
}

// A walker already in a pond (a player's drop, or a pond dug under it) wades out and does not go back in.
TEST_F(ZooAnimalWater, AWalkerStrandedInAPondWadesOutAndStaysOut)
{
    housed(kDryWalkerId, { 6, 6 }, 1);
    AnimalMotionTrace motion;
    WaterTrace water;
    thirstyTrip(motion, water);
    const auto stranded = FromFirstAllowedTile(water, Footing::dry);
    ASSERT_FALSE(stranded.empty()) << "it reached the bank";
    EXPECT_LT(stranded.front().tick, 1500u) << "and promptly";
    EXPECT_EQ(FirstOf(WaterViolations(stranded, Footing::dry)), "");
    // the fixture drops it at the pond bed, one step under the surface it then walks at
    EXPECT_EQ(FirstOf(MotionViolations(motion, { fastestStep(), 2 * kMaxZStepPerTick })), "");
}

// The flamingo wades (D-3590) and keeps out of the deep end. In the shallows it shows its wade pose (D-3652), drawn in its
// swim slot: legs cut at the shins, a ripple round them. With its walk frames it stood on top of the water. It walks there
// at its ordinary gait: a wader has no swim gait.
TEST_F(ZooAnimalWater, AFlamingoInShallowsShowsItsWadePose)
{
    housed("zoo.animal.flamingo", { 4, 6 }, 1);
    EXPECT_TRUE(species().habitat.wades) << "the flamingo's object says it wades";
    ASSERT_FALSE(species().canSwim()) << "a wader, not a swimmer";
    AnimalMotionTrace motion;
    WaterTrace water;
    leg({ 8, 6 }, motion, water);
    leg({ 4, 6 }, motion, water);
    EXPECT_GT(std::count_if(water.begin(), water.end(), [](const auto& s) { return s.visible && s.depth > 0; }), 60)
        << "it waded into the pond";
    EXPECT_GT(
        std::count_if(motion.begin(), motion.end(), [](const auto& s) { return s.anim == AnimalAnimation::swim; }), 60)
        << "with its wade pose";
    EXPECT_FALSE(Flooded(motion.back())) << "and waded out again";
    EXPECT_EQ(FirstOf(MediumViolations(motion, Flooded)), "") << "the wade pose exactly where the tile is flooded";
    EXPECT_EQ(FirstOf(WaterViolations(water, Footing::shallow)), "");
    EXPECT_EQ(FirstOf(FlickerViolations(water)), "") << "no visible-hidden-visible at the water's edge";
    EXPECT_EQ(FirstOf(MotionViolations(motion, { fastestStep() })), "") << "no teleports at the water's edge";
    const auto& object = *context->GetObjectManager().GetLoadedObject<AnimalObject>(speciesIndex);
    for (const auto stage : { LifeStage::adult, LifeStage::juvenile })
    {
        EXPECT_NE(
            object.getRelativeImage(AnimalAnimation::swim, 0, 0, stage),
            object.getRelativeImage(AnimalAnimation::walk, 0, 0, stage))
            << "its own wade frames are drawn, not the walk fallback";
    }
}

TEST_F(ZooAnimalWater, AFlamingoSentIntoADeepPoolStopsAtItsEdge)
{
    housed("zoo.animal.flamingo", { 4, 6 }, 2);
    AnimalMotionTrace motion;
    WaterTrace water;
    leg({ 8, 6 }, motion, water);
    EXPECT_EQ(FirstOf(WaterViolations(water, Footing::shallow)), "");
}

// A swimmer swims on any flooded tile, not only in the deep: a pond is water too.
TEST_F(ZooAnimalWater, AnOtterInAShallowPondSwims)
{
    housed(kOtterId, { 4, 6 }, 1);
    AnimalMotionTrace motion;
    WaterTrace water;
    leg({ 8, 6 }, motion, water);
    leg({ 4, 6 }, motion, water);
    EXPECT_EQ(FirstOf(MediumViolations(motion, Flooded)), "") << "swim exactly where the tile is flooded";
    EXPECT_EQ(FirstOf(MotionViolations(motion, { fastestStep() })), "") << "no teleports at the water's edge";
    EXPECT_GT(std::count_if(motion.begin(), motion.end(), [](const auto& s) { return s.anim == AnimalAnimation::swim; }), 60);
}

// A swimmer in a pond pen (one land step, as every starter's) walks into the water, swims across with its own swim
// frames, and climbs out on the far bank and back, every tick visible and within its gait.
class ZooSwimmerInAPondPen : public ZooAnimalWater
{
protected:
    void expectEntersTheWaterAndSwims(std::string_view speciesId)
    {
        housed(speciesId, { 4, 6 }, 1);
        AnimalMotionTrace motion;
        WaterTrace water;
        leg({ 8, 6 }, motion, water);
        leg({ 4, 6 }, motion, water);
        const auto inWater = std::count_if(
            water.begin(), water.end(), [](const auto& s) { return s.visible && s.depth > 0; });
        EXPECT_GT(inWater, 60) << "it entered the pond";
        EXPECT_GT(
            std::count_if(motion.begin(), motion.end(), [](const auto& s) { return s.anim == AnimalAnimation::swim; }), 60)
            << "with its swim frames";
        EXPECT_FALSE(Flooded(motion.back())) << "and climbed out again";
        EXPECT_EQ(FirstOf(MediumViolations(motion, Flooded)), "") << "swim exactly where the tile is flooded";
        EXPECT_EQ(FirstOf(WaterViolations(water, Footing::any)), "");
        EXPECT_EQ(FirstOf(FlickerViolations(water)), "") << "no visible-hidden-visible at the water's edge";
        EXPECT_EQ(FirstOf(MotionViolations(motion, { fastestStep() })), "") << "no teleports at the water's edge";
        const auto& object = *context->GetObjectManager().GetLoadedObject<AnimalObject>(speciesIndex);
        for (const auto stage : { LifeStage::adult, LifeStage::juvenile })
        {
            EXPECT_NE(
                object.getRelativeImage(AnimalAnimation::swim, 0, 0, stage),
                object.getRelativeImage(AnimalAnimation::walk, 0, 0, stage))
                << "its own swim frames are drawn, not the walk fallback";
        }
    }
};

// D-3610: the capybara swims.
TEST_F(ZooSwimmerInAPondPen, ACapybaraInAPondPenEntersTheWaterAndSwims)
{
    expectEntersTheWaterAndSwims("zoo.animal.capybara");
}

// D-3651: the elephant swims (bathes), as it does by habit in zoos.
TEST_F(ZooSwimmerInAPondPen, AnElephantInAPondPenEntersTheWaterAndSwims)
{
    expectEntersTheWaterAndSwims("zoo.animal.elephant");
}

// D-3654: the tiger swims, a pond-pen swimmer with swim 0.6.
TEST_F(ZooSwimmerInAPondPen, ATigerInAPondPenEntersTheWaterAndSwims)
{
    expectEntersTheWaterAndSwims("zoo.animal.tiger");
}

TEST_F(ZooAnimalWater, APenguinInAShallowPondSwims)
{
    housed(kPenguinId, { 4, 6 }, 1);
    AnimalMotionTrace motion;
    WaterTrace water;
    leg({ 8, 6 }, motion, water);
    leg({ 4, 6 }, motion, water);
    EXPECT_EQ(FirstOf(MediumViolations(motion, Flooded)), "");
    EXPECT_EQ(FirstOf(MotionViolations(motion, { fastestStep() })), "");
}

// Evan's autosave (ZOO_WATER_SAVE=<file>, ZOO_WATER_MONTHS=<n, default 1>, ZOO_WATER_TRACE_DIR=<dir> for CSVs): every
// keeper, vet and animal is traced against the map's water for the months asked, and nothing may stand where its footing
// forbids. Skipped without the variable; the fixtures above are the permanent checks.
// A flamingo whose only water is a deep pool drinks from the bank (review of D-3595: it was offered the deep tile itself,
// which it may not enter, and never drank).
TEST_F(ZooAnimalWater, AFlamingoWithOnlyADeepPoolDrinksFromTheBank)
{
    housed("zoo.animal.flamingo", { 4, 6 }, 2);
    AnimalMotionTrace motion;
    WaterTrace water;
    thirstyTrip(motion, water);
    ASSERT_EQ(animal().state, AnimalState::drinking) << "it reached a drink point";
    EXPECT_EQ(FirstOf(WaterViolations(water, Footing::shallow)), "") << "and never stood in the deep end";
    uint8_t thirstWhileDrinking = animal().thirst;
    for (uint32_t i = 0; i < 1200 && animal().state == AnimalState::drinking; i++)
    {
        tick(1);
        thirstWhileDrinking = std::max(thirstWhileDrinking, animal().thirst);
    }
    EXPECT_GT(thirstWhileDrinking, 0) << "the drink was taken";
}

// D-3595: "the animals just walk over the water trough too." A trough is a full-tile object: animals walk round it and
// drink from the tile beside it, and a keeper refilling it stands beside it too.
namespace
{
    constexpr std::string_view kTrough = "zoo.scenery_small.water_trough";
    constexpr TileCoordsXY kTroughRow[]{ { 6, 5 }, { 6, 6 }, { 6, 7 } };
} // namespace

// The exhibit 4..9 x 4..8 with a wall of troughs on x = 6, y 5..7; the only ways from west to east are along y = 4 and
// y = 8.
class ZooAnimalTrough : public ZooAnimalWater
{
protected:
    void housedBehindTroughs(std::string_view speciesId, const TileCoordsXY& start)
    {
        buildPen();
        Zoo::ScriptedParkBuilder builder(gameState(), *context);
        for (const auto& tile : kTroughRow)
            builder.scenery(tile, kTrough);
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        speciesIndex = loadSpeciesObject(speciesId);
        ASSERT_NE(speciesIndex, kObjectEntryIndexNull);
        const auto pen = encloseAround(start);
        ASSERT_FALSE(pen.IsNull());
        auto* animal = spawnAnimal(start, pen, speciesIndex);
        ASSERT_NE(animal, nullptr);
        animalId = animal->id;
        tick(1);
    }

    TileCoordsXY tileOf()
    {
        return TileCoordsXY{ CoordsXY{ animal().x, animal().y } };
    }
};

// A roaming hop that would cross the row is not made (as for any fence): whatever the animal does, it never stands on one.
TEST_F(ZooAnimalTrough, AWalkerSentAcrossATroughRowNeverStandsOnATrough)
{
    housedBehindTroughs("zoo.animal.capybara", { 4, 6 });
    AnimalMotionTrace motion;
    WaterTrace water;
    leg({ 9, 6 }, motion, water);
    leg({ 4, 6 }, motion, water);
    EXPECT_EQ(FirstOf(TroughViolations(water)), "") << "never on a trough";
    EXPECT_EQ(FirstOf(MotionViolations(motion, { fastestStep() })), "") << "no teleports";
}

TEST_F(ZooAnimalTrough, AThirstyWalkerDrinksFromBesideTheTrough)
{
    housedBehindTroughs("zoo.animal.capybara", { 4, 6 });
    AnimalMotionTrace motion;
    WaterTrace water;
    thirstyTrip(motion, water);
    ASSERT_EQ(animal().state, AnimalState::drinking) << "it reached its drink point";
    EXPECT_EQ(FirstOf(TroughViolations(water)), "");
    EXPECT_FALSE(water.back().onTrough) << "it drinks from a neighbouring tile";
}

// A trough dropped on an animal's tile: it steps off and keeps off.
TEST_F(ZooAnimalTrough, AWalkerUnderAPlacedTroughStepsOffAndStaysOff)
{
    housedBehindTroughs("zoo.animal.capybara", { 4, 6 });
    animal().moveTo({ centreOf({ 6, 6 }), WalkingZ(centreOf({ 6, 6 })) });
    AnimalMotionTrace motion;
    WaterTrace water;
    leg({ 9, 6 }, motion, water);
    const auto off = FromFirstOffTrough(water);
    ASSERT_FALSE(off.empty()) << "it stepped off the trough";
    EXPECT_LT(off.front().tick, 600u) << "and promptly";
    EXPECT_EQ(FirstOf(TroughViolations(off)), "");
}

// The stand tile for a trough beside a pond is dry land, not the pond.
TEST_F(ZooAnimalTrough, ATroughBesideAPondIsServedFromTheBank)
{
    buildWaterExhibit(1);
    Zoo::ScriptedParkBuilder builder(gameState(), *context);
    builder.scenery({ 4, 6 }, kTrough); // west bank of the pool x 5..8; its neighbours are the pool, the wall and dry land
    ASSERT_TRUE(builder.finish().success);
    speciesIndex = loadSpeciesObject(kDryWalkerId);
    const auto pen = encloseAround({ 4, 8 });
    auto* spawned = spawnAnimal({ 4, 8 }, pen, speciesIndex);
    ASSERT_NE(spawned, nullptr);
    animalId = spawned->id;
    tick(1);
    AnimalMotionTrace motion;
    WaterTrace water;
    thirstyTrip(motion, water);
    ASSERT_EQ(animal().state, AnimalState::drinking);
    EXPECT_EQ(FirstOf(TroughViolations(water)), "");
    EXPECT_EQ(FirstOf(WaterViolations(water, Footing::dry)), "") << "it never stood in the pool to reach the trough";
}

namespace
{
    struct Traced
    {
        std::string label;
        Footing footing{ Footing::dry };
        bool swimmer{};
        WaterTrace water;
        AnimalMotionTrace motion;
        bool isStaff{};
        std::vector<std::string> what; // staff: what the keeper was doing each tick (state, step, task)
    };

    Footing FootingOf(const AnimalObject& object)
    {
        switch (object.getSpecies().waterAccess())
        {
            case WaterAccess::dry:
                return Footing::dry;
            case WaterAccess::wade:
                return Footing::shallow;
            case WaterAccess::swim:
                return Footing::any;
        }
        return Footing::dry;
    }
} // namespace

TEST_F(ZooAnimalWater, SavedParkShowsNothingOnWaterItMayNotStandOn)
{
    const char* save = std::getenv("ZOO_WATER_SAVE");
    if (save == nullptr)
        GTEST_SKIP() << "ZOO_WATER_SAVE is not set";
    seed();
    ASSERT_TRUE(context->LoadParkFromFile(save)) << save;
    const char* monthsText = std::getenv("ZOO_WATER_MONTHS");
    const auto months = monthsText != nullptr ? std::strtoul(monthsText, nullptr, 10) : 1u;

    std::map<uint32_t, Traced> traced;
    const auto observe = [&](uint32_t tick) {
        for (auto* staff : EntityList<Staff>())
        {
            if (staff->assignedStaffType != StaffType::zookeeper && staff->assignedStaffType != StaffType::vet)
                continue;
            auto& t = traced[staff->id.ToUnderlying()];
            if (t.label.empty())
            {
                t.label = std::string(staff->assignedStaffType == StaffType::vet ? "vet " : "keeper ")
                    + std::to_string(staff->id.ToUnderlying());
                t.isStaff = true;
            }
            t.water.push_back(WaterSampleOf(tick, *staff));
            t.what.push_back(
                "state " + std::to_string(int(staff->state)) + " step " + std::to_string(int(PenVisit::StepOf(*staff)))
                + " kind " + std::to_string(int(PenVisit::KindOf(*staff))));
        }
        for (auto* animal : EntityList<Animal>())
        {
            const auto* object = context->GetObjectManager().GetLoadedObject<AnimalObject>(animal->speciesIndex);
            if (object == nullptr || animal->isHeld())
                continue;
            auto& t = traced[animal->id.ToUnderlying()];
            if (t.label.empty())
            {
                t.label = std::string(object->GetIdentifier()) + " " + std::to_string(animal->id.ToUnderlying());
                t.footing = FootingOf(*object);
                t.swimmer = object->getSpecies().canSwim();
            }
            t.water.push_back(WaterSampleOf(tick, *animal));
            t.motion.push_back(SampleOf(tick, *animal));
        }
    };

    const auto startMonths = gameState().date.GetMonthsElapsed();
    uint32_t ticks = 0;
    observe(ticks);
    while (gameState().date.GetMonthsElapsed() < startMonths + months && ticks < 200000)
    {
        tick(1);
        observe(++ticks);
    }

    const auto firstAllowed = [](const Traced& t) {
        const auto rest = FromFirstAllowedTile(t.water, t.footing);
        return rest.empty() ? UINT32_MAX : rest.front().tick;
    };
    size_t bad = 0;
    for (const auto& [id, t] : traced)
    {
        const auto violations = WaterViolations(FromFirstAllowedTile(t.water, t.footing), t.footing);
        std::set<std::pair<int32_t, int32_t>> tiles;
        for (const auto& s : FromFirstAllowedTile(t.water, t.footing))
            if (s.visible && FootingRefuses(t.footing, s.depth))
                tiles.insert({ s.position.x / 32, s.position.y / 32 });
        std::string medium;
        if (t.swimmer)
        {
            const auto m = MediumViolations(t.motion, Flooded);
            medium = std::to_string(m.size()) + " medium violations" + (m.empty() ? "" : ", first " + m.front());
        }
        std::cerr << "[water] " << t.label << ": " << t.water.size() << " ticks, " << violations.size()
                  << " ticks on forbidden water over " << tiles.size() << " tiles" << (medium.empty() ? "" : "; " + medium)
                  << (violations.empty() ? "" : "; first " + violations.front()) << "\n";
        bad += violations.size();
        std::map<std::string, size_t> doing;
        for (size_t i = 0; i < t.what.size(); i++)
            if (t.water[i].visible && FootingRefuses(t.footing, t.water[i].depth) && t.water[i].tick >= firstAllowed(t))
                doing[t.what[i]]++;
        for (const auto& [what, count] : doing)
            std::cerr << "[water]     " << count << " ticks on water while " << what << "\n";
        if (const char* dir = std::getenv("ZOO_WATER_TRACE_DIR"); dir != nullptr)
        {
            std::ofstream csv(std::string(dir) + "/" + std::to_string(id) + ".csv");
            csv << "tick,x,y,z,depth,visible\n";
            for (const auto& s : t.water)
                csv << s.tick << ',' << s.position.x << ',' << s.position.y << ',' << s.position.z << ',' << s.depth << ','
                    << s.visible << '\n';
        }
    }
    EXPECT_EQ(bad, 0u);

    size_t onTroughs = 0;
    for (const auto& [id, t] : traced)
    {
        const auto violations = TroughViolations(FromFirstOffTrough(t.water));
        std::set<std::pair<int32_t, int32_t>> tiles;
        for (const auto& s : FromFirstOffTrough(t.water))
            if (s.visible && s.onTrough)
                tiles.insert({ s.position.x / 32, s.position.y / 32 });
        if (!violations.empty())
            std::cerr << "[trough] " << t.label << ": " << violations.size() << " ticks on " << tiles.size()
                      << " trough tiles; first " << violations.front() << "\n";
        onTroughs += violations.size();
    }
    std::cerr << "[trough] " << onTroughs << " entity-ticks on trough tiles in all\n";
    EXPECT_EQ(onTroughs, 0u);
}
