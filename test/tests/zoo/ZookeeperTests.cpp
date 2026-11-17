/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAnimalFixture.h"

#include <cstdlib>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/PeepPickupAction.h>
#include <openrct2/actions/peep/StaffFireAction.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/network/Network.h>
#include <openrct2/object/Object.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/scripting/ScriptEngine.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalRemoveAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/staff/ZookeeperBehaviour.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kZookeeperAnimationsObjectId = "zoo.peep_animations.zookeeper";
    // Fixture keeper path: y = 3, x = 3..8. The enclosure (4..7, 4..7) faces it along +y.
    constexpr TileCoordsXY kKeeperStart{ 8, 3 };
    // Peeps walk at most 2 world units per axis per tick (kWalkingOffsetByDirection).
    constexpr int32_t kMaxPeepStepPerTick = 2;
    // Long enough to walk the 4-tile path, feed and walk away again.
    constexpr uint32_t kFeedRunTicks = 3000;
} // namespace

class ZooKeeper : public ZooAnimalFixture
{
protected:
    EnclosureId home = EnclosureId::GetNull();

    // The fixture park with one sated animal and an empty food stock.
    void buildParkWithAnimal()
    {
        buildPark();
        home = encloseAround({ 5, 5 });
        ASSERT_FALSE(home.IsNull());
        ASSERT_NE(spawnAnimal({ 5, 5 }, home), nullptr);
        ASSERT_EQ(enclosure(home)->foodStock, 0);
        ASSERT_TRUE(enclosure(home)->feedPoint.has_value());
    }

    // Hires a zookeeper through the normal staff hire action and places it on `tile`.
    Staff* hireKeeper(const TileCoordsXY& tile)
    {
        GameActions::StaffHireNewAction action(false, StaffType::zookeeper, kObjectEntryIndexNull, 0);
        gInUpdateCode = true;
        auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        EXPECT_EQ(result.error, GameActions::Status::ok) << result.getErrorMessage();
        if (result.error != GameActions::Status::ok)
            return nullptr;

        auto* keeper = gameState().entities.tryGetEntity<Staff>(
            result.getData<GameActions::StaffHireNewActionResult>().StaffEntityId);
        EXPECT_NE(keeper, nullptr);
        if (keeper == nullptr)
            return nullptr;
        const auto location = TileCoordsXYZ(CoordsXYZ{ tile.toCoordsXY(), TileElementHeight(tile.toCoordsXY()) });
        EXPECT_EQ(keeper->place(location, true).error, GameActions::Status::ok);
        return keeper;
    }

    Staff& keeper(EntityId id)
    {
        return *gameState().entities.getEntity<Staff>(id);
    }

    // Ticks until the keeper has left falling/one for its first patrol; the trace starts there.
    void tickUntilPatrolling(EntityId id)
    {
        for (int i = 0; i < 200 && keeper(id).state != PeepState::patrolling; i++)
            tick(1);
        ASSERT_EQ(keeper(id).state, PeepState::patrolling);
    }

    static bool HasPathAt(const CoordsXYZ& position)
    {
        for (auto* path : TileElementsView<PathElement>(TileCoordsXY{ CoordsXY{ position.x, position.y } }))
        {
            if (path != nullptr && path->getBaseZ() == position.z)
                return true;
        }
        return false;
    }
};

TEST_F(ZooKeeper, HireSucceeds)
{
    buildPark();
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);

    const auto expectedAnimations = context->GetObjectManager().GetLoadedObjectEntryIndex(kZookeeperAnimationsObjectId);
    ASSERT_NE(expectedAnimations, kObjectEntryIndexNull);
    EXPECT_EQ(hired->assignedStaffType, StaffType::zookeeper);
    EXPECT_EQ(hired->animationObjectIndex, expectedAnimations);
    EXPECT_GT(GetStaffWage(StaffType::zookeeper), 0);
}

// The uniform's recolour mask (M10, D-2005) draws in the staff's shirt colour: the hire action gives a zookeeper the
// zookeeper staff colour, dark green by default, and Paint.Staff.cpp draws its sprite with that as the primary colour.
TEST_F(ZooKeeper, HiredKeeperWearsStaffColour)
{
    buildPark();
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);

    EXPECT_EQ(StaffGetColour(StaffType::zookeeper), kZookeeperColour);
    EXPECT_EQ(hired->tShirtColour, StaffGetColour(StaffType::zookeeper));
}

TEST_F(ZooKeeper, WalksToFeedPointWhenStockLow)
{
    buildParkWithAnimal();
    const auto feedPoint = *enclosure(home)->feedPoint;
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;

    for (uint32_t i = 0; i < kFeedRunTicks && keeper(id).state != PeepState::feedingAnimals; i++)
        tick(1);

    ASSERT_EQ(keeper(id).state, PeepState::feedingAnimals);
    EXPECT_EQ(TileCoordsXYZ(keeper(id).nextLoc), feedPoint.pathTile);
}

TEST_F(ZooKeeper, FeedingRaisesStock)
{
    buildParkWithAnimal();
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;

    for (uint32_t i = 0; i < kFeedRunTicks && keeper(id).staffAnimalsFed == 0; i++)
        tick(1);

    EXPECT_EQ(keeper(id).staffAnimalsFed, 1u);
    EXPECT_EQ(enclosure(home)->foodStock, kRationsPerAnimal * 1);
    EXPECT_NE(keeper(id).state, PeepState::feedingAnimals);

    // Stock now covers the one animal, so the keeper doesn't feed again.
    tick(kFeedRunTicks);
    EXPECT_EQ(keeper(id).staffAnimalsFed, 1u);
}

// Per-tick trace through a whole feed: the keeper stays on footpath, never jumps, never
// vanishes, and moves through patrolling -> feedingAnimals -> patrolling with no other state.
TEST_F(ZooKeeper, NeverLeavesFootpath)
{
    buildParkWithAnimal();
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    tickUntilPatrolling(id);

    std::vector<PeepState> states{ keeper(id).state };
    auto previous = keeper(id).getLocation();
    for (uint32_t i = 0; i < kFeedRunTicks; i++)
    {
        tick(1);
        const auto& k = keeper(id);
        const auto position = k.getLocation();
        ASSERT_NE(position.x, kLocationNull) << "tick " << i << ": keeper vanished";
        ASSERT_TRUE(HasPathAt(position)) << "tick " << i << ": off path at " << position.x << "," << position.y << ","
                                         << position.z;
        ASSERT_LE(std::abs(position.x - previous.x), kMaxPeepStepPerTick) << "tick " << i;
        ASSERT_LE(std::abs(position.y - previous.y), kMaxPeepStepPerTick) << "tick " << i;
        ASSERT_EQ(position.z, previous.z) << "tick " << i;
        if (k.state != states.back())
            states.push_back(k.state);
        previous = position;
    }

    // stateReset passes through PeepState::one for one tick before patrolling resumes.
    const std::vector<PeepState> expected{ PeepState::patrolling, PeepState::feedingAnimals, PeepState::one,
                                           PeepState::patrolling };
    EXPECT_EQ(states, expected);
    EXPECT_EQ(keeper(id).staffAnimalsFed, 1u);
}

TEST_F(ZooKeeper, NoKeeperNoFeeding)
{
    buildParkWithAnimal();
    tick(kFeedRunTicks);
    EXPECT_EQ(enclosure(home)->foodStock, 0);
}

// A keeper only serves enclosures whose feed point is inside its patrol area.
TEST_F(ZooKeeper, IgnoresFeedPointOutsidePatrolArea)
{
    buildParkWithAnimal();
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    // Patrol cells are 4x4 tiles: this covers tiles x 8..11, y 0..3 but not the feed point (5, 3).
    hired->setPatrolArea(MapRange{ TileCoordsXY{ 8, 0 }.toCoordsXY(), TileCoordsXY{ 11, 3 }.toCoordsXY() }, true);

    tick(kFeedRunTicks);
    EXPECT_EQ(keeper(id).staffAnimalsFed, 0u);
    EXPECT_EQ(enclosure(home)->foodStock, 0);
}

namespace
{
    // An enclosure with a feed point on path tile (x, y), facing +y.
    Enclosure FeedableEnclosure(uint16_t id, int32_t x, int32_t y, uint16_t stock)
    {
        Enclosure enclosure;
        enclosure.id = EnclosureId::FromUnderlying(id);
        enclosure.tiles = { { x, y + 1 } };
        enclosure.feedPoint = ViewEdge{ { x, y, 14 }, 1 };
        enclosure.foodStock = stock;
        return enclosure;
    }

    bool Anywhere(const TileCoordsXY&)
    {
        return true;
    }
} // namespace

TEST(ZooKeeperChoice, PicksNearestEnclosureBelowHeadcount)
{
    const EnclosureRegistry registry({ FeedableEnclosure(0, 2, 2, 0), FeedableEnclosure(1, 10, 2, 0) }, 2);
    const std::vector<EnclosureHeadcount> headcounts{ { EnclosureId::FromUnderlying(0), 1 },
                                                      { EnclosureId::FromUnderlying(1), 1 } };
    EXPECT_EQ(FindEnclosureToFeed(registry, headcounts, { 9, 2 }, Anywhere), EnclosureId::FromUnderlying(1));
    EXPECT_EQ(FindEnclosureToFeed(registry, headcounts, { 3, 2 }, Anywhere), EnclosureId::FromUnderlying(0));
}

TEST(ZooKeeperChoice, TieGoesToLowestId)
{
    const EnclosureRegistry registry({ FeedableEnclosure(0, 2, 2, 0), FeedableEnclosure(1, 6, 2, 0) }, 2);
    const std::vector<EnclosureHeadcount> headcounts{ { EnclosureId::FromUnderlying(0), 1 },
                                                      { EnclosureId::FromUnderlying(1), 1 } };
    EXPECT_EQ(FindEnclosureToFeed(registry, headcounts, { 4, 2 }, Anywhere), EnclosureId::FromUnderlying(0));
}

TEST(ZooKeeperChoice, SkipsStockedEmptyAndUnreachableEnclosures)
{
    const EnclosureRegistry registry(
        { FeedableEnclosure(0, 2, 2, 3), FeedableEnclosure(1, 4, 2, 0), FeedableEnclosure(2, 6, 2, 0) }, 3);
    // 0: stock 3 covers 3 animals. 1: no animals. 2: hungry, but outside the patrol area.
    const std::vector<EnclosureHeadcount> headcounts{ { EnclosureId::FromUnderlying(0), 3 },
                                                      { EnclosureId::FromUnderlying(2), 1 } };
    const auto notAtSix = [](const TileCoordsXY& tile) { return tile.x != 6; };
    EXPECT_EQ(FindEnclosureToFeed(registry, headcounts, { 4, 2 }, notAtSix), std::nullopt);
    EXPECT_EQ(FindEnclosureToFeed(registry, headcounts, { 4, 2 }, Anywhere), EnclosureId::FromUnderlying(2));
}

namespace
{
    GameActions::Result ExecuteInUpdate(const GameActions::GameAction& action, GameState_t& gameState)
    {
        gInUpdateCode = true;
        auto result = GameActions::Execute(&action, gameState);
        gInUpdateCode = false;
        return result;
    }
} // namespace

class ZooKeeperSafety : public ZooKeeper
{
protected:
    void unloadZookeeperAnimations()
    {
        auto& objects = context->GetObjectManager();
        objects.UnloadObjects({ ObjectEntryDescriptor(kZookeeperAnimationsObjectId) });
        ASSERT_EQ(objects.GetLoadedObjectEntryIndex(kZookeeperAnimationsObjectId), kObjectEntryIndexNull);
    }

    // Ticks until the keeper is at the fence playing the feed animation (sub-state 1+).
    void tickUntilMidFeed(EntityId id)
    {
        for (uint32_t i = 0; i < kFeedRunTicks && !(keeper(id).state == PeepState::feedingAnimals && keeper(id).subState >= 1);
             i++)
            tick(1);
        ASSERT_EQ(keeper(id).state, PeepState::feedingAnimals);
        ASSERT_GE(keeper(id).subState, 1);
        ASSERT_EQ(keeper(id).staffAnimalsFed, 0u);
    }

    size_t staffCount()
    {
        size_t n = 0;
        for ([[maybe_unused]] auto* staff : EntityList<Staff>())
            n++;
        return n;
    }
};

TEST_F(ZooKeeperSafety, HireRefusedWithoutZookeeperObject)
{
    buildParkWithAnimal();
    unloadZookeeperAnimations();

    GameActions::StaffHireNewAction action(false, StaffType::zookeeper, kObjectEntryIndexNull, 0);
    const auto result = ExecuteInUpdate(action, gameState());

    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(staffCount(), 0u);
}

#ifdef ENABLE_SCRIPTING
// Review P1: a plugin turning a staff member into a zookeeper with no zookeeper animations loaded
// stored kObjectEntryIndexNull and crashed the next animation update.
TEST_F(ZooKeeperSafety, ScriptCannotMakeZookeeperWithoutAnimations)
{
    buildParkWithAnimal();
    GameActions::StaffHireNewAction hire(true, StaffType::handyman, kObjectEntryIndexNull, 0);
    const auto hired = ExecuteInUpdate(hire, gameState());
    ASSERT_EQ(hired.error, GameActions::Status::ok) << hired.getErrorMessage();
    const auto id = hired.getData<GameActions::StaffHireNewActionResult>().StaffEntityId;
    const auto animations = keeper(id).animationObjectIndex;
    unloadZookeeperAnimations();

    auto& scripts = static_cast<Scripting::ScriptEngine&>(context->GetScriptEngine());
    scripts.AddNetworkPlugin(R"(
        registerPlugin({
            name: 'zoo-staff-type', version: '1.0.0', authors: ['zoo-test'], type: 'remote', licence: 'MIT',
            targetApiVersion: 110,
            main: function () {
                var staff = map.getAllEntities('staff')[0];
                try { staff.staffType = 'zookeeper'; } catch (e) { }
            }
        });
    )");
    scripts.LoadTransientPlugins();
    scripts.Tick();

    EXPECT_EQ(keeper(id).assignedStaffType, StaffType::handyman);
    EXPECT_EQ(keeper(id).animationObjectIndex, animations);
    tick(64); // animation updates must not touch a null animation object
}
#endif

TEST_F(ZooKeeperSafety, FiredMidFeedDeliversNothing)
{
    buildParkWithAnimal();
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    tickUntilMidFeed(id);

    ASSERT_EQ(ExecuteInUpdate(GameActions::StaffFireAction(id), gameState()).error, GameActions::Status::ok);
    tick(kFeedRunTicks);

    EXPECT_EQ(staffCount(), 0u);
    EXPECT_EQ(enclosure(home)->foodStock, 0);
}

TEST_F(ZooKeeperSafety, PickedUpMidFeedDeliversNothingThenResumes)
{
    buildParkWithAnimal();
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    tickUntilMidFeed(id);

    const auto owner = Network::GetCurrentPlayerId();
    const auto spot = keeper(id).getLocation();
    ASSERT_EQ(
        ExecuteInUpdate(GameActions::PeepPickupAction(GameActions::PeepPickupType::pickup, id, spot, owner), gameState()).error,
        GameActions::Status::ok);
    tick(kFeedRunTicks / 4);
    EXPECT_EQ(enclosure(home)->foodStock, 0);
    EXPECT_EQ(keeper(id).staffAnimalsFed, 0u);

    // Put down at the start of the path, it walks back and feeds from scratch.
    const auto start = tileCentre(kKeeperStart);
    ASSERT_EQ(
        ExecuteInUpdate(GameActions::PeepPickupAction(GameActions::PeepPickupType::place, id, start, owner), gameState())
            .error,
        GameActions::Status::ok);
    for (uint32_t i = 0; i < kFeedRunTicks && keeper(id).staffAnimalsFed == 0; i++)
        tick(1);
    EXPECT_EQ(keeper(id).staffAnimalsFed, 1u);
    EXPECT_EQ(enclosure(home)->foodStock, kRationsPerAnimal * 1);
}

TEST_F(ZooKeeperSafety, EnclosureRemovedMidFeedDeliversNothing)
{
    buildParkWithAnimal();
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    tickUntilMidFeed(id);

    // The only animal goes, so the enclosure dissolves on the next zoo tick (D-102).
    EntityId animalId = EntityId::GetNull();
    for (auto* animal : EntityList<Animal>())
        animalId = animal->id;
    ASSERT_EQ(ExecuteInUpdate(AnimalRemoveAction(animalId), gameState()).error, GameActions::Status::ok);
    for (uint32_t i = 0; i < kFeedRunTicks && keeper(id).state == PeepState::feedingAnimals; i++)
        tick(1);

    EXPECT_NE(keeper(id).state, PeepState::feedingAnimals);
    EXPECT_EQ(enclosure(home), nullptr);
    EXPECT_EQ(keeper(id).staffAnimalsFed, 0u);
}
