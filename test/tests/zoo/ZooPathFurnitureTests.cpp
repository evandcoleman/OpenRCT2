/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3530..D-3534: the starters' paths. Queue lines, benches, litter bins, lamps and RCT2's trees and shrubs reach the
// player in RCT2 mode (the zoo path tool showed no queue and the scenery window no path items, because the parks never
// loaded the objects), and guests use what they are given: they queue for RCT2's carousel, sit on a bench and bin their
// litter, through the guests' own pathfinding and boarding code. No ambient spawns.

#include "ZooTestFixture.h"

#include <algorithm>
#include <cstdlib>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/entity/Litter.h>
#include <openrct2/management/Research.h>
#include <openrct2/actions/GameActionResult.h>
#include <openrct2/object/FootpathEntry.h>
#include <openrct2/object/FootpathSurfaceObject.h>
#include <openrct2/object/ObjectEntryManager.h>
#include <openrct2/object/ObjectLimits.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/object/SceneryGroupEntry.h>
#include <openrct2/object/SceneryGroupObject.h>
#include <openrct2/object/WallObject.h>
#include <openrct2/object/WallSceneryEntry.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/ShopItem.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/world/Footpath.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Scenery.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/MinimalPark.h>
#include <openrct2/zoo/ZooPark.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kCarousel = "rct2.ride.mgr1";
    constexpr std::string_view kBurgerBar = "rct2.ride.burgb";
    constexpr std::string_view kBench = "rct2.footpath_item.bench1";
    constexpr std::string_view kBin = "rct2.footpath_item.litter1";
    constexpr std::string_view kLamp = "rct2.footpath_item.lamp1";
    constexpr std::string_view kLampTwo = "rct2.footpath_item.lamp2";
    constexpr std::string_view kFence = "rct2.scenery_wall.wmf";
    constexpr std::string_view kTree = "rct2.scenery_small.tic";
    constexpr std::string_view kShrub = "rct2.scenery_small.ts0";
    constexpr std::string_view kFlowerBed = "rct2.scenery_small.tck";
    constexpr std::string_view kHedge = "rct2.scenery_wall.whg";
    constexpr std::string_view kPlantsGroup = "zoo.scenery_group.plants";
    constexpr std::string_view kFencesGroup = "zoo.scenery_group.fences";
    constexpr std::string_view kZooTree = "zoo.scenery_small.tree";
    constexpr std::string_view kZooFence = "zoo.wall.fence_wood";
    constexpr std::string_view kWaterFeatures = "rct2.scenery_group.scgwater";
    constexpr uint8_t kLandHeight = 14;
    constexpr TileCoordsXY kCentre{ 10, 10 };
    constexpr TileCoordsXY kEntrance{ 10, 8 };
    constexpr TileCoordsXY kExit{ 10, 12 };
    constexpr TileCoordsXY kPathStart{ 3, 5 };
    constexpr int32_t kMaxStepPerTick = 4; // a guest walks a few units a tick; a teleport is a tile or more
    constexpr uint32_t kMaxTicks = 6000;
    constexpr uint32_t kMaxRideTicks = 20000; // the carousel waits for riders and runs its full cycle
    constexpr uint32_t kQueueGuests = 3;

    bool RunsOnRct2Data()
    {
        return std::getenv("ZOO_NO_RCT2") == nullptr;
    }

    // The loaded object of `type` with this identifier, or nullptr.
    const Object* Loaded(OpenRCT2::IObjectManager& objects, std::string_view id)
    {
        const auto index = objects.GetLoadedObjectEntryIndex(id);
        return index == kObjectEntryIndexNull ? nullptr : objects.GetLoadedObject(ObjectEntryDescriptor(id));
    }

    bool GroupHas(OpenRCT2::IObjectManager& objects, std::string_view group, ScenerySelection item)
    {
        const auto* entry = ObjectEntryManager::GetObjectEntry<SceneryGroupEntry>(objects.GetLoadedObjectEntryIndex(group));
        return entry != nullptr
            && std::any_of(entry->SceneryEntries.begin(), entry->SceneryEntries.end(), [item](const ScenerySelection& member) {
                   return member == item;
               });
    }

    ScenerySelection PathItem(OpenRCT2::IObjectManager& objects, std::string_view id)
    {
        return { SCENERY_TYPE_PATH_ITEM, objects.GetLoadedObjectEntryIndex(id) };
    }

    ScenerySelection SmallScenery(OpenRCT2::IObjectManager& objects, std::string_view id)
    {
        return { SCENERY_TYPE_SMALL, objects.GetLoadedObjectEntryIndex(id) };
    }
} // namespace

class ZooPathFurniture : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (!RunsOnRct2Data())
            GTEST_SKIP() << "RCT2 mode only (D-3226)";
        if (context->GetObjectRepository().FindObject(kBench) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.footpath_item.*) is not installed in build/data/object";
        seed();
    }

    // The starter, built and saved as the player gets it, then loaded.
    void openStarter(const StarterScenario& scenario)
    {
        const auto built = BuildStarterScenario(gameState(), *context, scenario);
        ASSERT_TRUE(built.success) << scenario.id << ": " << built.error;
        MemoryStream park;
        ExportStarterScenario(gameState(), park);
        park.SetPosition(0);
        ASSERT_TRUE(context->LoadParkFromStream(&park, std::string(scenario.id) + ".park", false, true)) << scenario.id;
    }

    // A path straight along y = 6 with a guest standing on it, away from the end.
    Guest& guestOnAShortPath(std::string_view addition)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(kLandHeight).ownAll().loadObject(ScriptedParkBuilder::kDefaultSpecies);
        builder.pathLine({ 3, 6 }, { 11, 6 });
        if (!addition.empty())
            builder.pathAddition({ 7, 6 }, addition);
        const auto result = builder.finish();
        EXPECT_TRUE(result.success) << result.error;
        const CoordsXYZ at = CoordsXYZ(TileCoordsXY{ 5, 6 }.toCoordsXY().toTileCentre(), MapGetSurfaceElementAt(TileCoordsXY{ 5, 6 })->getBaseZ());
        auto* guest = Guest::generate(at);
        EXPECT_NE(guest, nullptr);
        guest->outsideOfPark = false;
        EXPECT_EQ(guest->place(TileCoordsXYZ(at), true).error, GameActions::Status::ok);
        // Fed and cheerful, so nothing else sends it off the path.
        guest->hunger = 10;
        guest->thirst = 10;
        guest->happiness = 220;
        guest->happinessTarget = 220;
        guestId = guest->id;
        return *guest;
    }

    Guest* guest()
    {
        return getGameState().entities.getEntity<Guest>(guestId);
    }

    size_t litterCount()
    {
        size_t count = 0;
        for ([[maybe_unused]] auto* litter : EntityList<Litter>())
            count++;
        return count;
    }

    EntityId guestId{};
};

// ---- What the starters give the player ----

TEST_F(ZooPathFurniture, EveryStarterOffersTheFourRct2QueueLines)
{
    for (const auto& scenario : StarterScenarios())
    {
        openStarter(scenario);
        auto& objects = context->GetObjectManager();
        for (const auto* colour : { "blue", "red", "green", "yellow" })
        {
            const auto id = std::string("rct2.footpath_surface.queue_") + colour;
            const auto index = objects.GetLoadedObjectEntryIndex(id);
            ASSERT_NE(index, kObjectEntryIndexNull) << scenario.id << " lacks " << id;
            const auto* surface = GetPathSurfaceEntry(index);
            ASSERT_NE(surface, nullptr);
            EXPECT_TRUE((surface->Flags & FOOTPATH_ENTRY_FLAG_IS_QUEUE) != 0) << id << " is not a queue surface";
        }
        EXPECT_NE(Loaded(objects, kPathSurfaceObject), nullptr) << "the ordinary path stays";
    }
}

TEST_F(ZooPathFurniture, EveryStarterOpensWithABenchABinAndTwoLamps)
{
    for (const auto& scenario : StarterScenarios())
    {
        openStarter(scenario);
        auto& objects = context->GetObjectManager();
        for (const auto item : { kBench, kBin, kLamp, kLampTwo })
        {
            ASSERT_NE(objects.GetLoadedObjectEntryIndex(item), kObjectEntryIndexNull) << scenario.id << " lacks " << item;
            EXPECT_TRUE(IsSceneryAvailableToBuild(PathItem(objects, item))) << scenario.id << ": " << item << " is not buildable";
        }
        EXPECT_TRUE(IsSceneryAvailableToBuild(PathItem(objects, "zoo.footpath_addition.donation_box")))
            << scenario.id << ": the zoo's own path item stays";
    }
}

TEST_F(ZooPathFurniture, EveryStarterOpensWithRct2sTreesAndShrubs)
{
    for (const auto& scenario : StarterScenarios())
    {
        openStarter(scenario);
        auto& objects = context->GetObjectManager();
        ASSERT_NE(objects.GetLoadedObjectEntryIndex(kTree), kObjectEntryIndexNull) << scenario.id;
        ASSERT_NE(objects.GetLoadedObjectEntryIndex(kShrub), kObjectEntryIndexNull) << scenario.id;
        EXPECT_TRUE(IsSceneryAvailableToBuild(SmallScenery(objects, kTree))) << scenario.id;
        EXPECT_TRUE(IsSceneryAvailableToBuild(SmallScenery(objects, kShrub))) << scenario.id;
    }
}

// D-3532: RCT2's fences bound a pen like the starters' own (strength 1), but an upstream door is a strength-0 wall,
// an open edge to the enclosure detector. The starters offer the fences and no door.
TEST_F(ZooPathFurniture, EveryStarterOffersRct2FencesButNoUpstreamDoor)
{
    for (const auto& scenario : StarterScenarios())
    {
        openStarter(scenario);
        auto& objects = context->GetObjectManager();
        ASSERT_NE(objects.GetLoadedObjectEntryIndex(kFence), kObjectEntryIndexNull) << scenario.id;
        EXPECT_TRUE(IsSceneryAvailableToBuild({ SCENERY_TYPE_WALL, objects.GetLoadedObjectEntryIndex(kFence) }))
            << scenario.id << ": " << kFence;
        for (ObjectEntryIndex i = 0; i < kMaxWallSceneryObjects; i++)
        {
            auto* wall = objects.GetLoadedObject<WallObject>(i);
            if (wall == nullptr || wall->GetIdentifier().substr(0, 4) == "zoo.")
                continue;
            const auto* entry = static_cast<const WallSceneryEntry*>(wall->GetLegacyData());
            EXPECT_FALSE(entry->flags.has(WallSceneryFlag::isDoor) && IsSceneryAvailableToBuild({ SCENERY_TYPE_WALL, i }))
                << scenario.id << " offers the door " << wall->GetIdentifier();
        }
    }
}

// D-3600: the scenery window makes a tab of every invented group, so the zoo's plants and RCT2's trees were two tabs, and
// the zoo's fences and RCT2's fences two more. The zoo's two groups list RCT2's members beside their own, and the
// starters do not load RCT2's own trees, shrubs, gardens or fences groups.
TEST_F(ZooPathFurniture, EveryStarterHasOnePlantsTabHoldingZooAndRct2Plants)
{
    for (const auto& scenario : StarterScenarios())
    {
        openStarter(scenario);
        auto& objects = context->GetObjectManager();
        for (const auto plant : { kZooTree, kTree, kShrub, kFlowerBed })
        {
            const auto item = SmallScenery(objects, plant);
            ASSERT_NE(item.EntryIndex, kObjectEntryIndexNull) << scenario.id << " lacks " << plant;
            EXPECT_TRUE(GroupHas(objects, kPlantsGroup, item)) << scenario.id << ": " << plant << " is not on the plants tab";
            EXPECT_TRUE(IsSceneryAvailableToBuild(item)) << scenario.id << ": " << plant;
        }
        EXPECT_TRUE(GroupHas(objects, kPlantsGroup, { SCENERY_TYPE_WALL, objects.GetLoadedObjectEntryIndex(kHedge) }))
            << scenario.id << ": the hedge is not on the plants tab";
        for (const auto group : { "rct2.scenery_group.scgtrees", "rct2.scenery_group.scgshrub", "rct2.scenery_group.scggardn" })
            EXPECT_EQ(objects.GetLoadedObjectEntryIndex(group), kObjectEntryIndexNull)
                << scenario.id << " still loads " << group << " beside the zoo's plants tab";
    }
}

TEST_F(ZooPathFurniture, EveryStarterHasOneFencesTabHoldingZooAndRct2Fences)
{
    for (const auto& scenario : StarterScenarios())
    {
        openStarter(scenario);
        auto& objects = context->GetObjectManager();
        for (const auto fence : { kZooFence, kFence })
        {
            const auto index = objects.GetLoadedObjectEntryIndex(fence);
            ASSERT_NE(index, kObjectEntryIndexNull) << scenario.id << " lacks " << fence;
            EXPECT_TRUE(GroupHas(objects, kFencesGroup, { SCENERY_TYPE_WALL, index }))
                << scenario.id << ": " << fence << " is not on the fences tab";
        }
        EXPECT_EQ(objects.GetLoadedObjectEntryIndex("rct2.scenery_group.scgfence"), kObjectEntryIndexNull)
            << scenario.id << " still loads RCT2's fences group beside the zoo's fences tab";
        // Neither tab holds a door (the plants tab's walls are hedges): a door is an open edge to the pen detector.
        for (const auto groupId : { kFencesGroup, kPlantsGroup })
        {
            const auto* group = ObjectEntryManager::GetObjectEntry<SceneryGroupEntry>(objects.GetLoadedObjectEntryIndex(groupId));
            ASSERT_NE(group, nullptr);
            size_t walls = 0;
            for (const auto& member : group->SceneryEntries)
            {
                auto* wall = objects.GetLoadedObject<WallObject>(member.EntryIndex);
                if (member.SceneryType != SCENERY_TYPE_WALL || wall == nullptr || wall->GetIdentifier().starts_with("zoo."))
                    continue;
                walls++;
                const auto* entry = static_cast<const WallSceneryEntry*>(wall->GetLegacyData());
                EXPECT_FALSE(entry->flags.has(WallSceneryFlag::isDoor))
                    << scenario.id << ": door " << wall->GetIdentifier() << " in " << groupId;
            }
            EXPECT_GT(walls, 0u) << scenario.id << ": " << groupId << " holds no upstream wall to check";
        }
    }
}

// Exactly one invented group holds plants and one holds fences: no starter shows a second tab of either.
TEST_F(ZooPathFurniture, NoSecondInventedGroupHoldsTheTreesOrTheFences)
{
    for (const auto& scenario : StarterScenarios())
    {
        openStarter(scenario);
        auto& objects = context->GetObjectManager();
        const auto tree = SmallScenery(objects, kTree);
        const auto fence = ScenerySelection{ SCENERY_TYPE_WALL, objects.GetLoadedObjectEntryIndex(kFence) };
        for (ObjectEntryIndex i = 0; i < kMaxSceneryGroupObjects; i++)
        {
            const auto* group = ObjectEntryManager::GetObjectEntry<SceneryGroupEntry>(i);
            if (group == nullptr || !SceneryGroupIsInvented(i))
                continue;
            const auto id = objects.GetLoadedObject(ObjectType::sceneryGroup, i)->GetIdentifier();
            const bool plants = std::find(group->SceneryEntries.begin(), group->SceneryEntries.end(), tree) != group->SceneryEntries.end();
            const bool fences = std::find(group->SceneryEntries.begin(), group->SceneryEntries.end(), fence) != group->SceneryEntries.end();
            EXPECT_EQ(plants, id == kPlantsGroup) << scenario.id << ": " << id;
            EXPECT_EQ(fences, id == kFencesGroup) << scenario.id << ": " << id;
        }
    }
}

// D-3601: a park saved before D-3600 also loads RCT2's trees, shrubs, gardens and fences groups. The scenery window hides
// the tab of an upstream group whose loaded members all sit in a zoo group, and only that tab.
TEST_F(ZooPathFurniture, AnOlderParksRct2GroupsAreFoldedIntoTheZooTabs)
{
    openStarter(StarterScenarios().front());
    auto& objects = context->GetObjectManager();
    const auto loadAsBefore = [&objects](std::string_view groupId) {
        const auto* group = dynamic_cast<const SceneryGroupObject*>(objects.LoadObject(groupId));
        ASSERT_NE(group, nullptr) << groupId;
        const auto items = group->GetItems();
        for (const auto& item : items)
        {
            objects.LoadObject(item.GetName());
        }
    };
    for (const auto group : { "rct2.scenery_group.scgtrees", "rct2.scenery_group.scgshrub", "rct2.scenery_group.scggardn",
                              "rct2.scenery_group.scgfence" })
        loadAsBefore(group);
    const auto folded = [&objects](std::string_view id) {
        return IsSceneryGroupFoldedIntoZooGroup(objects.GetLoadedObjectEntryIndex(id));
    };
    for (const auto group : { "rct2.scenery_group.scgtrees", "rct2.scenery_group.scgshrub", "rct2.scenery_group.scggardn",
                              "rct2.scenery_group.scgfence" })
        EXPECT_TRUE(folded(group)) << group << " still shows as a second tab";
    // Groups with something the zoo tabs lack, and the zoo's own, keep their tabs.
    for (const std::string_view group : { std::string_view("rct2.scenery_group.scgpathx"), kWaterFeatures, kPlantsGroup, kFencesGroup, std::string_view("zoo.scenery_group.care") })
        EXPECT_FALSE(folded(group)) << group << " must keep its tab";
}

// An upstream park is untouched: with no species loaded, an RCT2 group stays its own tab even when a zoo group lists
// all its members.
TEST_F(ZooPathFurniture, AnUpstreamParksGroupsKeepTheirTabs)
{
    auto& objects = context->GetObjectManager();
    objects.UnloadAll();
    for (const auto group : { kPlantsGroup, std::string_view("rct2.scenery_group.scgtrees") })
    {
        const auto* object = dynamic_cast<const SceneryGroupObject*>(objects.LoadObject(group));
        ASSERT_NE(object, nullptr) << group;
        const auto items = object->GetItems();
        for (const auto& item : items)
            objects.LoadObject(item.GetName());
    }
    ASSERT_FALSE(IsZooPark());
    EXPECT_FALSE(IsSceneryGroupFoldedIntoZooGroup(objects.GetLoadedObjectEntryIndex("rct2.scenery_group.scgtrees")));
}

// D-3533, changed by D-3600: the flower beds moved onto the plants tab and open with it. Water features are still
// researched, last, as RCT2's own group.
TEST_F(ZooPathFurniture, WaterFeaturesAreResearchedNotGivenAtTheStart)
{
    for (const auto& scenario : StarterScenarios())
    {
        openStarter(scenario);
        auto& objects = context->GetObjectManager();
        const auto index = objects.GetLoadedObjectEntryIndex(kWaterFeatures);
        ASSERT_NE(index, kObjectEntryIndexNull) << scenario.id << " lacks " << kWaterFeatures;
        EXPECT_FALSE(SceneryGroupIsInvented(index)) << scenario.id << ": " << kWaterFeatures << " is given at the start";
        const auto& waiting = getGameState().researchItemsUninvented;
        EXPECT_TRUE(std::any_of(
            waiting.begin(), waiting.end(),
            [index](const ResearchItem& item) {
                return item.type == Research::EntryType::scenery && item.entryIndex == index;
            }))
            << scenario.id << ": " << kWaterFeatures << " is not on the research list";
    }
}

// ---- What guests do with it ----

class ZooQueues : public ZooPathFurniture
{
protected:
    void SetUp() override
    {
        ZooPathFurniture::SetUp();
        if (IsSkipped())
            return;
        for (const auto object : { kCarousel, kBurgerBar })
            if (context->GetObjectRepository().FindObject(object) == nullptr)
                GTEST_SKIP() << object << " is not installed in build/data/object";
    }
};

// D-3530: guests walk up a queue line into RCT2's carousel (mgr1), wait in it, and ride.
TEST_F(ZooQueues, GuestsQueueForTheCarouselAndRideIt)
{
    ScriptedParkBuilder builder(gameState(), *context);
    builder.map(20, 20)
        .flatLand(kLandHeight)
        .ownAll()
        .loadObject(ScriptedParkBuilder::kDefaultSpecies)
        .ridesEnabled(true)
        .pathLine(kPathStart, { 14, 5 })
        .pathLine({ 14, 5 }, { 14, 13 })
        .pathLine({ 14, 13 }, { 10, 13 })
        .queueLine({ 10, 6 }, { 10, 7 });
    builder.ride(kCarousel)
        .track(TrackElemType::flatTrack3x3, kCentre, 0, MapGetSurfaceElementAt(kCentre)->getBaseZ())
        .rideEntrance(kEntrance)
        .rideExit(kExit)
        .openRide()
        .boardRiders(kPathStart, kQueueGuests);
    const auto built = builder.finish();
    ASSERT_TRUE(built.success) << built.error;
    gameState().cheats.disableAllBreakdowns = true;
    auto* carousel = GetRide(built.rides.front());
    ASSERT_NE(carousel, nullptr);

    for (const auto tile : { TileCoordsXY{ 10, 6 }, TileCoordsXY{ 10, 7 } })
    {
        const PathElement* found = nullptr;
        for (const auto* element : TileElementsView<PathElement>(tile))
            found = element;
        ASSERT_NE(found, nullptr);
        EXPECT_TRUE(found->isQueue()) << "(" << tile.x << "," << tile.y << ") is not a queue tile";
    }

    bool queued = false;
    bool vanished = false;
    int32_t largestStep = 0;
    std::vector<CoordsXY> last(built.riders.size());
    uint32_t tick = 0;
    for (; tick < kMaxRideTicks && carousel->totalCustomers < kQueueGuests; tick++)
    {
        for (size_t i = 0; i < built.riders.size(); i++)
        {
            auto* guest = getGameState().entities.getEntity<Guest>(built.riders[i]);
            if (guest == nullptr)
            {
                vanished = true;
                continue;
            }
            const auto pos = guest->getLocation();
            if (tick != 0 && pos.x != kLocationNull && last[i].x != kLocationNull)
                largestStep = std::max(largestStep, std::max(std::abs(pos.x - last[i].x), std::abs(pos.y - last[i].y)));
            last[i] = { pos.x, pos.y };
            if (guest->state == PeepState::queuingFront || guest->state == PeepState::queuing)
                queued = true;
        }
        this->tick(1);
    }
    EXPECT_FALSE(vanished);
    EXPECT_TRUE(queued) << "no guest waited in the queue line";
    EXPECT_EQ(carousel->totalCustomers, kQueueGuests) << "every guest rode within " << tick << " ticks";
    EXPECT_LE(largestStep, kMaxStepPerTick) << "a guest jumped";
}

// D-3530: a queue line in front of an RCT2 stall leaves it working: the guest still walks up and buys.
TEST_F(ZooQueues, AStallStillSellsToAGuestWalkingUpAQueueTile)
{
    ScriptedParkBuilder builder(gameState(), *context);
    builder.map(16, 16)
        .flatLand(kLandHeight)
        .ownAll()
        .loadObject(ScriptedParkBuilder::kDefaultSpecies)
        .pathLine({ 2, 6 }, { 12, 6 })
        .queueLine({ 4, 6 }, { 5, 6 })
        .shop(kBurgerBar, { 4, 7 }, 3)
        .boardRiders({ 2, 6 }, 1);
    const auto built = builder.finish();
    ASSERT_TRUE(built.success) << built.error;
    auto* stall = GetRide(built.rides.front());
    ASSERT_NE(stall, nullptr);
    uint32_t tick = 0;
    for (; tick < kMaxTicks && stall->numPrimaryItemsSold + stall->numSecondaryItemsSold == 0; tick++)
        this->tick(1);
    EXPECT_GT(stall->numPrimaryItemsSold + stall->numSecondaryItemsSold, 0u) << "nothing sold within " << tick << " ticks";
}

// D-3531..D-3534: a tired guest sits on a bench, and only where there is one.
TEST_F(ZooPathFurniture, ATiredGuestSitsOnABench)
{
    guestOnAShortPath(kBench);
    guest()->energy = 20;
    bool sat = false;
    for (uint32_t tick = 0; tick < kMaxTicks && !sat; tick++)
    {
        sat = guest()->state == PeepState::sitting;
        this->tick(1);
    }
    EXPECT_TRUE(sat) << "the guest never sat down";
}

TEST_F(ZooPathFurniture, ATiredGuestNeverSitsWhereThereIsNoBench)
{
    guestOnAShortPath({});
    guest()->energy = 20;
    for (uint32_t tick = 0; tick < kMaxTicks; tick++)
    {
        ASSERT_NE(guest()->state, PeepState::sitting) << "sat with no bench, tick " << tick;
        this->tick(1);
    }
}

// A guest with an empty container walks to a bin and uses it instead of dropping litter.
TEST_F(ZooPathFurniture, AGuestPutsItsEmptyBoxInABin)
{
    guestOnAShortPath(kBin);
    guest()->giveItem(ShopItem::emptyBurgerBox);
    ASSERT_TRUE(guest()->hasEmptyContainer());
    bool usedTheBin = false;
    for (uint32_t tick = 0; tick < kMaxTicks && guest()->hasEmptyContainer(); tick++)
    {
        usedTheBin = usedTheBin || guest()->state == PeepState::usingBin;
        this->tick(1);
    }
    EXPECT_TRUE(usedTheBin) << "the guest never walked to the bin";
    EXPECT_FALSE(guest()->hasEmptyContainer()) << "the box is still in the guest's pocket";
    EXPECT_EQ(litterCount(), 0u) << "the guest littered beside a bin";
}

// Capture helper, not a check: with ZOO_CAPTURE_PARK=<file> it saves Duckweed Common with a carousel on a queue line,
// benches, bins, lamps and trees along the path, and thirty guests lined up for the ride. `openrct2-cli screenshot` in RCT2
// mode turns it into the D-3534 capture. Skipped otherwise.
TEST_F(ZooPathFurniture, WritesTheCapturePark)
{
    const char* out = std::getenv("ZOO_CAPTURE_PARK");
    if (out == nullptr)
        GTEST_SKIP() << "set ZOO_CAPTURE_PARK to write the capture park";
    const auto* duckweed = FindStarterScenario("duckweed-common");
    ASSERT_NE(duckweed, nullptr);
    const auto built = BuildStarterScenario(gameState(), *context, *duckweed);
    ASSERT_TRUE(built.success) << built.error;
    gameState().park.cash = 5000000; // a capture park, built without the scenario's budget
    ScriptedParkBuilder builder(gameState(), *context, ScriptedParkBuilder::Mode::attach);
    constexpr TileCoordsXY kRide{ 5, 24 };
    builder.queueLine({ 5, 17 }, { 5, 21 }).pathLine({ 5, 27 }, { 7, 27 }).pathLine({ 7, 27 }, { 7, 17 });
    builder.ride(kCarousel)
        .track(TrackElemType::flatTrack3x3, kRide, 0, MapGetSurfaceElementAt(kRide)->getBaseZ())
        .rideEntrance({ 5, 22 })
        .rideExit({ 5, 26 })
        .openRide();
    for (const auto [tile, item] : { std::pair<TileCoordsXY, std::string_view>{ { 4, 16 }, kLamp },
                                     { { 6, 16 }, kBench },
                                     { { 7, 16 }, kBin },
                                     { { 13, 16 }, kLampTwo },
                                     { { 7, 20 }, kBench },
                                     { { 7, 23 }, kBin },
                                     { { 7, 18 }, kLamp },
                                     { { 7, 25 }, kLampTwo } })
        builder.pathAddition(tile, item);
    for (const auto tile : { TileCoordsXY{ 9, 23 }, { 9, 26 }, { 11, 24 }, { 3, 25 }, { 4, 28 } })
        builder.scenery(tile, kTree);
    for (const auto tile : { TileCoordsXY{ 10, 22 }, { 10, 27 }, { 4, 29 }, { 8, 28 } })
        builder.scenery(tile, kShrub);
    builder.boardRiders({ 4, 16 }, 30);
    const auto attached = builder.finish();
    ASSERT_TRUE(attached.success) << attached.error;
    gameState().cheats.disableAllBreakdowns = true;
    tick(150);
    ParkFileExporter exporter;
    FileStream stream(out, FileMode::write);
    exporter.Export(gameState(), stream, kParkFileSaveCompressionLevel);
}
