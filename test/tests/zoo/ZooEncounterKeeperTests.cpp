/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M23a step 10 (D-3309, D-3337): the keeper side of an encounter kiosk. A keeper with nothing to recapture, feed or
// refill walks to the path tile of a kiosk with guests queued, stands at the keeper spot facing the pen
// (PeepState::hostingEncounter) and records itself as the kiosk's host; with no keeper nobody hosts. A stint is at most
// 6 sessions, after which the kiosk rests. The session itself (animal, payment, clock) is step 11, so the sessions
// here are counted through the API step 11 will call.
//
// Guests are scripted as in ZooEncounterGuest: each is placed watching across the hatch's edge with a short stand
// timer, so the join goes through the real seam. A per-tick trace of the keeper checks it is visible every tick and
// never moves more than a walking step (no teleport), and holds still at the spot.

#include "StaffMotionTrace.h"
#include "ZooAnimalFixture.h"

#include <algorithm>
#include <cstdlib>
#include <gtest/gtest.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/encounter/EncounterGuestQueue.h>
#include <openrct2/zoo/encounter/EncounterHost.h>
#include <openrct2/zoo/encounter/EncounterQueue.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <openrct2/zoo/staff/ZookeeperBehaviour.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kHatchId = "zoo.wall.encounter_kiosk";
    constexpr std::string_view kSteelId = "zoo.wall.fence_steel";
    constexpr std::string_view kZebraId = "zoo.animal.zebra";

    constexpr TileCoordsXY kPenMin{ 4, 4 };
    constexpr TileCoordsXY kPenMax{ 9, 8 };
    constexpr TileCoordsXY kHatchPenTile{ 6, 4 };
    constexpr TileCoordsXY kGatePenTile{ 8, 4 };
    constexpr TileCoordsXY kTroughTile{ 8, 7 };
    constexpr Direction kTowardPath = 3; // from a pen tile on the top row to the path at y = 3
    constexpr Direction kTowardPen = 1;  // from the path tile into the pen: the queue's view edge
    constexpr TileCoordsXY kKeeperStart{ 3, 3 };
    constexpr TileCoordsXY kLoose{ 5, 2 }; // north of the path, outside the pen
    constexpr TileCoordsXY kHome{ 5, 6 };

    constexpr money64 kRichCash = 1000;
    constexpr uint8_t kHappy = 200;
    constexpr uint8_t kViewEndsSoon = 2;
    constexpr uint32_t kArriveTicks = 1500;  // a keeper walks three tiles and settles in far sooner
    constexpr uint32_t kQueueSettleTicks = 80;
    constexpr int32_t kSpotTolerance = 3;

    // The keeper spot on the kiosk's path tile.
    CoordsXY KeeperSpot(const TileCoordsXYZ& pathTile)
    {
        return CoordsXY{ pathTile.x * 32, pathTile.y * 32 } + kFenceSpotOffsets[kTowardPen];
    }
} // namespace

// The record rules, over plain state: no map, keeper or clock.
TEST(ZooEncounterHost, ATakenKioskStartsAFreshStintAndAFullOneRests)
{
    const KioskKey key{ { 6, 4 }, 14, kTowardPath };
    const EntityId keeper = EntityId::FromUnderlying(7);
    auto state = WithGuestQueued({}, key, EntityId::FromUnderlying(1));
    ASSERT_TRUE(IsAwaitingHost(*FindRecord(state, key), 100));

    state = WithHost(std::move(state), key, keeper);
    EXPECT_EQ(FindRecord(state, key)->host, keeper);
    EXPECT_EQ(FindHostedRecord(state, keeper), FindRecord(state, key));
    EXPECT_EQ(FindRecord(state, key)->stint, 0);

    for (int i = 0; i < kMaxSessionsPerStint + 3; i++)
        state = WithSessionCounted(std::move(state), key);
    EXPECT_EQ(FindRecord(state, key)->stint, kMaxSessionsPerStint) << "a stint never counts past its cap";
    EXPECT_TRUE(IsStintFull(*FindRecord(state, key)));

    // Released at tick 1000 with a full stint: it rests kStintRestTicks, then takes a fresh stint.
    state = WithHostReleased(std::move(state), key, 1000);
    const auto& rested = *FindRecord(state, key);
    EXPECT_TRUE(rested.host.IsNull());
    EXPECT_TRUE(IsResting(rested, 1000));
    EXPECT_FALSE(IsAwaitingHost(rested, 1000 + kStintRestTicks - 1));
    EXPECT_TRUE(IsAwaitingHost(rested, 1000 + kStintRestTicks));
    state = WithHost(std::move(state), key, keeper);
    EXPECT_EQ(FindRecord(state, key)->stint, 0);
}

TEST(ZooEncounterHost, TheRestIsMeasuredAcrossTheStampWrap)
{
    const KioskKey key{ { 6, 4 }, 14, kTowardPath };
    auto state = WithGuestQueued({}, key, EntityId::FromUnderlying(1));
    state = WithHost(std::move(state), key, EntityId::FromUnderlying(7));
    for (int i = 0; i < kMaxSessionsPerStint; i++)
        state = WithSessionCounted(std::move(state), key);

    state = WithHostReleased(std::move(state), key, 65500);
    EXPECT_TRUE(IsResting(*FindRecord(state, key), 100)) << "136 ticks after, across the wrap";
    EXPECT_FALSE(IsResting(*FindRecord(state, key), static_cast<uint16_t>(65500 + kStintRestTicks)));
}

TEST(ZooEncounterHost, ALeftStintThatWasNotFullEndsAndAnEmptyKioskIsDropped)
{
    const KioskKey key{ { 6, 4 }, 14, kTowardPath };
    const EntityId guest = EntityId::FromUnderlying(1);
    auto state = WithGuestQueued({}, key, guest);
    state = WithHost(std::move(state), key, EntityId::FromUnderlying(7));
    state = WithSessionCounted(std::move(state), key);
    state = WithSessionCounted(std::move(state), key);

    state = WithHostReleased(std::move(state), key, 500);
    EXPECT_EQ(FindRecord(state, key)->stint, 0) << "an interrupted stint is over";
    EXPECT_TRUE(IsAwaitingHost(*FindRecord(state, key), 500)) << "so the next keeper may start at once";

    state = WithHost(std::move(state), key, EntityId::FromUnderlying(7));
    state = WithoutGuest(std::move(state), guest);
    state = WithHostReleased(std::move(state), key, 600);
    EXPECT_EQ(FindRecord(state, key), nullptr) << "nobody queued, no host, no session: no record";
}

class ZooEncounterKeeper : public ZooAnimalFixture
{
protected:
    void SetUp() override
    {
        ZooAnimalFixture::SetUp();
        context->GetSimModules().attractions().setViewAttemptChance(Sim::AttractionRegistry::kViewAttemptAlways);
    }

    // A 16x16 park: a footpath along y = 3, a steel-fenced 6x5 pen below it with an encounter hatch and a gate on the
    // path side and two zebras in it. Food is stocked unless `hungry`, and a dry trough is added with `dryTrough`.
    void buildKioskPen(bool hungry = false, bool dryTrough = false)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll().pathLine({ 3, 3 }, { 10, 3 });
        builder.fenceRect(kPenMin, kPenMax, kSteelId)
            .removeFence(kHatchPenTile, kTowardPath)
            .removeFence(kGatePenTile, kTowardPath);
        builder.fence(kHatchPenTile, kTowardPath, kHatchId);
        builder.fence(kGatePenTile, kTowardPath, kGateObject);
        if (dryTrough)
            builder.scenery(kTroughTile, kTroughObject).dryTroughs(kTroughTile, kTroughTile);
        const auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
        const auto index = loadSpeciesObject(kZebraId);
        ASSERT_NE(index, kObjectEntryIndexNull);
        pen = encloseAround({ 5, 5 });
        ASSERT_FALSE(pen.IsNull());
        spawnAnimal({ 6, 6 }, pen, index);
        spawnAnimal({ 7, 6 }, pen, index);
        tick(1); // the first zoo tick scans habitats
        const auto& habitats = GetZooState(gameState()).habitats;
        const auto it = std::find_if(habitats.begin(), habitats.end(), [this](const auto& h) { return h.id == pen; });
        ASSERT_NE(it, habitats.end());
        ASSERT_EQ(it->kiosks.size(), 1u);
        kiosk = it->kiosks.front();
        ASSERT_TRUE(PenOffer(pen).has_value());
        if (!hungry)
            zoo().enclosures.addFood(pen, 1000);
        auto* module = dynamic_cast<ZooModule*>(context->GetSimModules().find(ZooModule::kId));
        ASSERT_NE(module, nullptr);
        module->setCareSettings({ .enabled = false }); // no illness or care rolls: only the keeper's own priorities matter
        for (auto* animal : EntityList<Animal>())
            animal->condition = AnimalCondition::none;
    }

    ZooState& zoo()
    {
        return GetZooState(gameState());
    }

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

    // A guest standing across the kiosk's edge at watching position `position`, whose view ends soon.
    EntityId placeWatcher(uint8_t position, uint8_t standFor = kViewEndsSoon)
    {
        const auto at = tileCentre({ kiosk.pathTile.x, kiosk.pathTile.y });
        auto* guest = Guest::generate(at);
        EXPECT_NE(guest, nullptr);
        if (guest == nullptr)
            return EntityId::GetNull();
        guest->outsideOfPark = false;
        EXPECT_EQ(guest->place(kiosk.pathTile, true).error, GameActions::Status::ok);
        const auto spot = CoordsXY{ kiosk.pathTile.x * 32, kiosk.pathTile.y * 32 }
            + kWatchingPositionOffsets[kTowardPen | (position << 2)];
        guest->moveTo({ spot.x, spot.y, kiosk.pathTile.toCoordsXYZ().z });
        guest->nextLoc = kiosk.pathTile.toCoordsXYZ();
        guest->setState(PeepState::watching);
        guest->currentRide = RideId::GetNull();
        guest->currentSeat = kSeatFlagAttraction;
        guest->var37 = static_cast<uint8_t>(kTowardPen | (position << 2));
        guest->subState = 1;
        guest->timeToStand = standFor;
        guest->cashInPocket = kRichCash;
        guest->happiness = kHappy;
        guest->happinessTarget = kHappy;
        guest->setDestination(spot, 3);
        return guest->id;
    }

    // `count` guests joined to the kiosk's line.
    std::vector<EntityId> queueGuests(uint8_t count)
    {
        std::vector<EntityId> ids;
        for (uint8_t position = 0; position < count; position++)
            ids.push_back(placeWatcher(position, kViewEndsSoon + 2 * position));
        tick(kQueueSettleTicks);
        EXPECT_EQ(queue().size(), count);
        return ids;
    }

    const KioskRecord* record()
    {
        return FindRecord(zoo().encounters, kiosk.key);
    }

    std::vector<EntityId> queue()
    {
        const auto* r = record();
        return r == nullptr ? std::vector<EntityId>{} : r->queue;
    }

    EntityId host()
    {
        const auto* r = record();
        return r == nullptr ? EntityId::GetNull() : r->host;
    }

    // Ticks until `done` or `limit` ticks; the tick count it took (limit when it never held).
    template<typename Pred>
    uint32_t until(Pred done, uint32_t limit)
    {
        for (uint32_t i = 0; i < limit; i++)
        {
            if (done())
                return i;
            tick(1);
        }
        return limit;
    }

    // The keeper has arrived at the spot and holds it: the kiosk's host, ready for a session.
    bool isAtSpot(const Staff& staff)
    {
        const auto spot = KeeperSpot(kiosk.pathTile);
        return record() != nullptr && record()->host == staff.id && IsHostReady(gameState(), *record())
            && std::abs(staff.x - spot.x) <= kSpotTolerance && std::abs(staff.y - spot.y) <= kSpotTolerance;
    }

    EnclosureId pen = EnclosureId::GetNull();
    EncounterKiosk kiosk;
};

TEST_F(ZooEncounterKeeper, WithoutAKeeperNobodyHostsTheKiosk)
{
    buildKioskPen();
    queueGuests(2);

    tick(kArriveTicks);

    ASSERT_NE(record(), nullptr);
    EXPECT_TRUE(host().IsNull());
    EXPECT_EQ(record()->phase, EncounterPhase::idle);
}

TEST_F(ZooEncounterKeeper, AKeeperWalksToTheSpotFacesThePenAndHosts)
{
    buildKioskPen();
    queueGuests(2);
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;

    // Per tick: visible, no teleport; once it is hosting, it stands at the spot and does not move.
    auto previous = keeper(id).getLocation();
    bool hosting = false;
    for (uint32_t t = 0; t < kArriveTicks && !(hosting && isAtSpot(keeper(id))); t++)
    {
        tick(1);
        const auto& k = keeper(id);
        ASSERT_NE(k.x, kLocationNull) << "hidden at tick " << t;
        const auto step = std::abs(k.x - previous.x) + std::abs(k.y - previous.y);
        ASSERT_LE(step, StaffMotionTrace::kMaxStepPerTick) << "teleport at tick " << t;
        previous = k.getLocation();
        hosting = hosting || k.state == PeepState::hostingEncounter;
    }
    ASSERT_TRUE(hosting) << "the keeper never began hosting";
    ASSERT_TRUE(isAtSpot(keeper(id))) << "and never reached the keeper spot";
    EXPECT_EQ(keeper(id).state, PeepState::hostingEncounter);
    EXPECT_EQ(host(), id);
    EXPECT_EQ(keeper(id).orientation, kTowardPen << 3) << "facing the pen";

    // Held: the same place for another 200 ticks, still the kiosk's host.
    const auto held = keeper(id).getLocation();
    for (uint32_t t = 0; t < 200; t++)
    {
        tick(1);
        ASSERT_EQ(keeper(id).getLocation(), held) << "the host moved at hold tick " << t;
    }
    EXPECT_EQ(keeper(id).state, PeepState::hostingEncounter);
    EXPECT_EQ(host(), id);
    EXPECT_TRUE(IsHostReady(gameState(), *record()));
}

TEST_F(ZooEncounterKeeper, FeedingComesBeforeHosting)
{
    buildKioskPen(/*hungry*/ true);
    queueGuests(1);
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    ASSERT_EQ(enclosure(pen)->foodStock, 0);

    int32_t fedAt = -1;
    int32_t hostedAt = -1;
    for (uint32_t t = 0; t < 2 * kArriveTicks && hostedAt < 0; t++)
    {
        tick(1);
        if (fedAt < 0 && keeper(id).state == PeepState::feedingAnimals)
            fedAt = static_cast<int32_t>(t);
        if (keeper(id).state == PeepState::hostingEncounter)
            hostedAt = static_cast<int32_t>(t);
    }
    ASSERT_GE(hostedAt, 0) << "the keeper never began hosting";
    ASSERT_GE(fedAt, 0);
    EXPECT_LT(fedAt, hostedAt) << "feeding is higher priority";
    EXPECT_GT(enclosure(pen)->foodStock, 0) << "it hosts only once the pen is fed";
}

TEST_F(ZooEncounterKeeper, RefillingComesBeforeHosting)
{
    buildKioskPen(/*hungry*/ false, /*dryTrough*/ true);
    ASSERT_FALSE(zoo().troughLevels.empty());
    ASSERT_LT(zoo().troughLevels.front().level, kRefillBelowDrinks);
    queueGuests(1);
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;

    int32_t refilledAt = -1;
    int32_t hostedAt = -1;
    for (uint32_t t = 0; t < 2 * kArriveTicks && hostedAt < 0; t++)
    {
        tick(1);
        if (refilledAt < 0 && keeper(id).state == PeepState::tendingEnclosure
            && PenVisit::KindOf(keeper(id)) == PenVisit::TaskKind::refill)
            refilledAt = static_cast<int32_t>(t);
        if (keeper(id).state == PeepState::hostingEncounter)
            hostedAt = static_cast<int32_t>(t);
    }
    ASSERT_GE(hostedAt, 0) << "the keeper never began hosting";
    ASSERT_GE(refilledAt, 0);
    EXPECT_LT(refilledAt, hostedAt) << "refilling is higher priority";
    EXPECT_GE(zoo().troughLevels.front().level, kRefillBelowDrinks) << "the trough was refilled first";
}

TEST_F(ZooEncounterKeeper, ARecaptureBetweenSessionsTakesTheHostAway)
{
    buildKioskPen();
    queueGuests(2);
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    ASSERT_LT(until([&] { return keeper(id).state == PeepState::hostingEncounter; }, kArriveTicks), kArriveTicks);

    // One of the two zebras gets out and stands north of the path, its home the pen.
    auto* animal = EntityList<Animal>().begin().operator*();
    const auto centre = kLoose.toCoordsXY().toTileCentre();
    animal->moveTo({ centre, TileElementHeight(centre) });
    animal->enclosure = EnclosureId::GetNull();
    animal->homeTile = kHome;
    zoo().enclosuresDirty = true;

    const auto recapturing = [&] {
        return keeper(id).state == PeepState::tendingEnclosure && PenVisit::KindOf(keeper(id)) == PenVisit::TaskKind::recapture;
    };
    const auto before = keeper(id).getLocation();
    const auto left = until([&] { return keeper(id).state != PeepState::hostingEncounter; }, 600);
    ASSERT_LT(left, 600u) << "the host stayed";
    EXPECT_TRUE(host().IsNull()) << "it gave up the kiosk";
    EXPECT_LE(std::abs(keeper(id).x - before.x) + std::abs(keeper(id).y - before.y), 4) << "it left without a jump";
    EXPECT_LT(until(recapturing, 400), 400u) << "and went after the escapee";
}

TEST_F(ZooEncounterKeeper, AStintOfSixSessionsEndsAndTheKioskRestsBeforeAFreshOne)
{
    buildKioskPen();
    queueGuests(4);
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    ASSERT_LT(until([&] { return keeper(id).state == PeepState::hostingEncounter && isAtSpot(keeper(id)); }, kArriveTicks),
              kArriveTicks);

    // Step 11 reports each session as it ends. Five leave the keeper hosting, the sixth fills the stint.
    for (int session = 1; session < kMaxSessionsPerStint; session++)
    {
        CountHostedSession(gameState(), kiosk.key);
        tick(2);
        EXPECT_EQ(keeper(id).state, PeepState::hostingEncounter) << "session " << session;
        EXPECT_TRUE(IsHostReady(gameState(), *record())) << "session " << session;
    }
    CountHostedSession(gameState(), kiosk.key);
    EXPECT_FALSE(IsHostReady(gameState(), *record())) << "no seventh session on this stint";
    const auto stood = until([&] { return keeper(id).state != PeepState::hostingEncounter; }, 10);
    ASSERT_LT(stood, 10u) << "the keeper leaves after the sixth";
    EXPECT_TRUE(host().IsNull());
    EXPECT_EQ(record()->stint, kMaxSessionsPerStint) << "the full stint is remembered while the kiosk rests";
    CountHostedSession(gameState(), kiosk.key);
    EXPECT_EQ(record()->stint, kMaxSessionsPerStint) << "a seventh does not extend it";

    // It rests: for kStintRestTicks no keeper takes it, though guests still queue and the keeper is next to it.
    for (uint32_t t = 0; t < kStintRestTicks - 20; t++)
    {
        tick(1);
        ASSERT_NE(keeper(id).state, PeepState::hostingEncounter) << "rested kiosk hosted at rest tick " << t;
    }
    ASSERT_FALSE(queue().empty()) << "the guests are still waiting";

    // Then a fresh stint can start.
    ASSERT_LT(until([&] { return keeper(id).state == PeepState::hostingEncounter; }, kArriveTicks), kArriveTicks);
    EXPECT_EQ(host(), id);
    EXPECT_EQ(record()->stint, 0);
}

TEST_F(ZooEncounterKeeper, AHostWhoseQueueEmptiesLeavesWhereItStands)
{
    buildKioskPen();
    const auto guests = queueGuests(2);
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    ASSERT_LT(until([&] { return keeper(id).state == PeepState::hostingEncounter && isAtSpot(keeper(id)); }, kArriveTicks),
              kArriveTicks);

    const auto at = keeper(id).getLocation();
    for (const auto guest : guests)
        ReleaseGuestInPlace(gameState(), guest);
    // Staff update on their own step clock, so it takes a few ticks to notice.
    ASSERT_LT(until([&] { return keeper(id).state != PeepState::hostingEncounter; }, 20), 20u);

    EXPECT_NE(keeper(id).state, PeepState::hostingEncounter);
    EXPECT_EQ(record(), nullptr) << "nobody queued and no host: the record is gone";
    EXPECT_EQ(keeper(id).getLocation(), at) << "no teleport on leaving";
}

TEST_F(ZooEncounterKeeper, ReleaseHostStandsTheKeeperDownAndFreesTheKiosk)
{
    buildKioskPen();
    queueGuests(2);
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    ASSERT_LT(until([&] { return keeper(id).state == PeepState::hostingEncounter; }, kArriveTicks), kArriveTicks);
    CountHostedSession(gameState(), kiosk.key);
    const auto at = keeper(id).getLocation();

    ReleaseHost(gameState(), kiosk.key);

    ASSERT_NE(record(), nullptr);
    EXPECT_TRUE(host().IsNull());
    EXPECT_EQ(record()->stint, 0) << "an aborted stint is over";
    EXPECT_NE(keeper(id).state, PeepState::hostingEncounter);
    EXPECT_EQ(keeper(id).getLocation(), at);
}

TEST_F(ZooEncounterKeeper, AKeeperHostingWithoutAMatchingRecordCarriesOnAsNormal)
{
    buildKioskPen();
    auto* hired = hireKeeper(kKeeperStart);
    ASSERT_NE(hired, nullptr);
    const auto id = hired->id;
    tick(5);
    keeper(id).setState(PeepState::hostingEncounter); // as a load might leave it, with no kiosk listing it

    tick(2);

    EXPECT_NE(keeper(id).state, PeepState::hostingEncounter);
}

TEST_F(ZooEncounterKeeper, TwoKeepersNeverHostTheSameKiosk)
{
    buildKioskPen();
    queueGuests(2);
    auto* first = hireKeeper(kKeeperStart);
    auto* second = hireKeeper({ 10, 3 });
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    const auto a = first->id;
    const auto b = second->id;

    // Whether one of them was ever the host: the host can have left by the last tick (the queue empties, or a stint
    // ends), so the end state says nothing about who hosted. D-3521 moved the other keeper's RNG draws and with them
    // the tick the guests leave.
    bool wasHosted = false;
    for (uint32_t t = 0; t < kArriveTicks; t++)
    {
        tick(1);
        const int hosting = (keeper(a).state == PeepState::hostingEncounter ? 1 : 0)
            + (keeper(b).state == PeepState::hostingEncounter ? 1 : 0);
        ASSERT_LE(hosting, 1) << "both keepers hosting at tick " << t;
        wasHosted = wasHosted || host() == a || host() == b;
    }
    EXPECT_TRUE(wasHosted);
}
