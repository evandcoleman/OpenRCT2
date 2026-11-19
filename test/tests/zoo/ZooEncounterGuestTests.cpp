/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M23a step 9 (D-3306, D-3307, D-3308, D-3312): the guest side of an encounter kiosk. A willing guest whose view across
// the hatch's edge ends joins the kiosk's queue and keeps standing there; the attraction seam holds it, moving up a slot
// is a walk, it gives up after 2048 ticks, and teardown releases it where it stands. The session, payment and effects
// are later steps, so nothing here pays or serves.
//
// Guests are scripted: each is placed watching across the hatch's edge with a short stand timer, so the view ends
// through Guest::updateWatching and the join goes through the real seam. Per-tick traces check every queued guest
// exists, is visible and never moves more than a walking step in one tick (no teleport).

#include "ZooAnimalFixture.h"

#include <algorithm>
#include <cstdlib>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionResult.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/peep/PeepActionFormat.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/encounter/EncounterGuestQueue.h>
#include <openrct2/zoo/encounter/EncounterKiosk.h>
#include <openrct2/zoo/encounter/EncounterQueue.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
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
    constexpr Direction kTowardPath = 3; // from the pen tile (6, 4) to the path (6, 3)
    constexpr Direction kTowardPen = 1;  // from the path tile (6, 3) into the pen: the queue's view edge

    constexpr money64 kRichCash = 1000;
    constexpr uint8_t kHappy = 200;
    constexpr int32_t kMaxStepPerTick = 4; // a guest walks a few units a tick; a teleport is a tile or more
    constexpr int32_t kArrivedWithin = 6;  // distance to its spot (x + y) at which a guest has arrived: its tolerance and a step
    constexpr uint32_t kSettleTicks = 400; // far more than the longest in-tile walk
    // A scripted watcher's view ends a few ticks after it is placed.
    constexpr uint8_t kViewEndsSoon = 2;

    struct Sample
    {
        bool exists{};
        bool isVisible{};
        CoordsXYZ pos;
        PeepState state{};
    };

    std::string ActionText(const Guest& guest, bool asGroup = false)
    {
        Formatter ft;
        formatPeepActionTo(guest, ft, asGroup);
        return FormatStringIDLegacy(STR_STRINGID, ft.Data());
    }
} // namespace

class ZooEncounterGuest : public ZooAnimalFixture
{
protected:
    void SetUp() override
    {
        ZooAnimalFixture::SetUp();
        context->GetSimModules().attractions().setViewAttemptChance(Sim::AttractionRegistry::kViewAttemptAlways);
    }

    // A 16x16 park: a footpath along y = 3, a steel-fenced 6x5 pen below it with an encounter hatch on the path side
    // and `species` living in it. The kiosk is open when this returns.
    void buildKioskPen(std::string_view species = kZebraId)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll().pathLine({ 3, 3 }, { 10, 3 });
        builder.fenceRect(kPenMin, kPenMax, kSteelId).removeFence(kHatchPenTile, kTowardPath);
        builder.fence(kHatchPenTile, kTowardPath, kHatchId);
        const auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
        const auto index = loadSpeciesObject(species);
        ASSERT_NE(index, kObjectEntryIndexNull);
        pen = encloseAround({ 5, 5 });
        ASSERT_FALSE(pen.IsNull());
        spawnAnimal({ 6, 6 }, pen, index);
        tick(1); // the first zoo tick scans habitats
        const auto& habitats = GetZooState(gameState()).habitats;
        const auto it = std::find_if(habitats.begin(), habitats.end(), [this](const auto& h) { return h.id == pen; });
        ASSERT_NE(it, habitats.end());
        ASSERT_EQ(it->kiosks.size(), 1u);
        kiosk = it->kiosks.front();
        ASSERT_TRUE(PenOffer(pen).has_value()) << "the kiosk is open";
    }

    // The world position of watching position `position` on the kiosk's path tile.
    CoordsXY watchingSpot(uint8_t position) const
    {
        return CoordsXY{ kiosk.pathTile.x * 32, kiosk.pathTile.y * 32 } + kWatchingPositionOffsets[kTowardPen | (position << 2)];
    }

    // A guest standing at watching position `position` across the kiosk's edge, whose view ends `standFor` stand
    // steps from now. Paid up and happy unless the test says otherwise.
    EntityId placeWatcher(uint8_t position, uint8_t standFor = kViewEndsSoon, money64 cash = kRichCash, uint8_t happiness = kHappy)
    {
        const auto at = tileCentre({ kiosk.pathTile.x, kiosk.pathTile.y });
        auto* guest = Guest::generate(at);
        EXPECT_NE(guest, nullptr);
        if (guest == nullptr)
            return EntityId::GetNull();
        guest->outsideOfPark = false;
        EXPECT_EQ(guest->place(kiosk.pathTile, true).error, GameActions::Status::ok);
        const auto spot = watchingSpot(position);
        guest->moveTo({ spot.x, spot.y, kiosk.pathTile.toCoordsXYZ().z });
        guest->nextLoc = kiosk.pathTile.toCoordsXYZ(); // what falling onto the path would have set
        guest->setState(PeepState::watching);
        guest->currentRide = RideId::GetNull();
        guest->currentSeat = kSeatFlagAttraction;
        guest->var37 = static_cast<uint8_t>(kTowardPen | (position << 2));
        guest->subState = 1;
        guest->timeToStand = standFor;
        guest->cashInPocket = cash;
        guest->happiness = happiness;
        guest->happinessTarget = happiness;
        guest->setDestination(spot, 3);
        return guest->id;
    }

    Guest& guestWith(EntityId id)
    {
        auto* guest = gameState().entities.getEntity<Guest>(id);
        EXPECT_NE(guest, nullptr);
        return *guest;
    }

    // The queue at the kiosk, front first (empty when it has no record).
    std::vector<EntityId> queue()
    {
        const auto* record = FindRecord(GetZooState(gameState()).encounters, kiosk.key);
        return record == nullptr ? std::vector<EntityId>{} : record->queue;
    }

    bool isQueued(EntityId id)
    {
        return IsQueued(GetZooState(gameState()).encounters, id);
    }

    Sample sample(EntityId id)
    {
        const auto* guest = gameState().entities.getEntity<Guest>(id);
        if (guest == nullptr)
            return {};
        return { true, guest->x != kLocationNull, guest->getLocation(), guest->state };
    }

    // Ticks, recording every guest in `ids` each tick, and checks the presentation invariants on the whole run:
    // the guest exists and is visible every tick and never moves more than a walking step.
    std::vector<std::vector<Sample>> traceTicks(const std::vector<EntityId>& ids, uint32_t ticks)
    {
        std::vector<std::vector<Sample>> traces(ids.size());
        for (size_t i = 0; i < ids.size(); i++)
            traces[i].push_back(sample(ids[i]));
        for (uint32_t t = 0; t < ticks; t++)
        {
            tick(1);
            for (size_t i = 0; i < ids.size(); i++)
                traces[i].push_back(sample(ids[i]));
        }
        for (size_t i = 0; i < ids.size(); i++)
            expectContinuous(traces[i], "guest " + std::to_string(i));
        return traces;
    }

    static void expectContinuous(const std::vector<Sample>& trace, const std::string& who)
    {
        for (size_t t = 0; t < trace.size(); t++)
        {
            SCOPED_TRACE(who + " tick " + std::to_string(t));
            ASSERT_TRUE(trace[t].exists) << "the guest vanished";
            ASSERT_TRUE(trace[t].isVisible) << "the guest was hidden";
            if (t == 0)
                continue;
            const auto step = std::max(std::abs(trace[t].pos.x - trace[t - 1].pos.x), std::abs(trace[t].pos.y - trace[t - 1].pos.y));
            EXPECT_LE(step, kMaxStepPerTick) << "teleport from " << trace[t - 1].pos.x << "," << trace[t - 1].pos.y << " to "
                                             << trace[t].pos.x << "," << trace[t].pos.y;
            EXPECT_EQ(trace[t].pos.z, trace[t - 1].pos.z);
        }
    }

    EnclosureId pen = EnclosureId::GetNull();
    EncounterKiosk kiosk;
};

TEST_F(ZooEncounterGuest, AWillingGuestAtTheKioskJoinsTheQueueAndKeepsStanding)
{
    buildKioskPen();
    const auto id = placeWatcher(0);
    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);

    EXPECT_EQ(queue(), std::vector<EntityId>{ id });
    const auto& guest = guestWith(id);
    EXPECT_EQ(guest.state, PeepState::watching) << "queued guests stay watching (D-3308)";
    EXPECT_NE(guest.currentSeat & kSeatFlagEncounter, 0);
    EXPECT_EQ(guest.currentSeat & kSeatFlagAttraction, 0) << "the view itself is over";
    EXPECT_GT(guest.timeInQueue, kSettleTicks - 40) << "its wait is counted from the tick it joined";
    EXPECT_LT(guest.timeInQueue, kSettleTicks);
}

TEST_F(ZooEncounterGuest, ABrokeGuestDoesNotJoin)
{
    buildKioskPen();
    const auto id = placeWatcher(0, kViewEndsSoon, /*cash*/ 29); // the zebra costs 30

    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);

    EXPECT_GE(enclosure(pen)->stats.views, 1u) << "its view did end";
    EXPECT_TRUE(queue().empty());
    EXPECT_EQ(guestWith(id).currentSeat & kSeatFlagEncounter, 0);
}

TEST_F(ZooEncounterGuest, AnUnwillingGuestDoesNotJoin)
{
    buildKioskPen();
    const auto id = placeWatcher(0, kViewEndsSoon, kRichCash, /*happiness*/ 5); // 5 x 3 = 15 < 30

    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);

    EXPECT_GE(enclosure(pen)->stats.views, 1u) << "its view did end";
    EXPECT_TRUE(queue().empty());
    EXPECT_EQ(guestWith(id).currentSeat & kSeatFlagEncounter, 0);
}

TEST_F(ZooEncounterGuest, ARepeatVisitorDoesNotJoin)
{
    buildKioskPen();
    const auto id = placeWatcher(0);
    GetZooState(gameState()).encounters.servedGuests.push_back(id);

    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);

    EXPECT_GE(enclosure(pen)->stats.views, 1u) << "its view did end";
    EXPECT_TRUE(queue().empty()) << "one encounter a visit (D-3306)";
    EXPECT_EQ(guestWith(id).currentSeat & kSeatFlagEncounter, 0);
}

TEST_F(ZooEncounterGuest, AFifthGuestDoesNotJoinAFullQueue)
{
    buildKioskPen();
    std::vector<EntityId> first;
    for (uint8_t position = 0; position < 4; position++)
        first.push_back(placeWatcher(position, kViewEndsSoon + 2 * position));
    // A fifth, standing on top of the first (the edge has only four slots), whose view ends after the four joined.
    const auto fifth = placeWatcher(0, 60);

    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);

    EXPECT_EQ(queue().size(), kMaxKioskQueue);
    EXPECT_FALSE(isQueued(fifth));
    EXPECT_EQ(guestWith(fifth).currentSeat & kSeatFlagEncounter, 0);
    for (const auto id : first)
        EXPECT_TRUE(isQueued(id));
}

TEST_F(ZooEncounterGuest, QueuedGuestsFormALineAtTheFourSlotsInJoinOrder)
{
    buildKioskPen();
    // Standing in reverse order, so each has to walk to its slot.
    const std::vector<EntityId> ids{ placeWatcher(3, 2), placeWatcher(2, 6), placeWatcher(1, 10) };

    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);

    ASSERT_EQ(queue(), ids);
    for (size_t slot = 0; slot < ids.size(); slot++)
    {
        const auto& guest = guestWith(ids[slot]);
        const auto spot = watchingSpot(static_cast<uint8_t>(slot));
        EXPECT_LE(std::abs(guest.x - spot.x) + std::abs(guest.y - spot.y), kArrivedWithin) << "slot " << slot;
        EXPECT_EQ(guest.var37, kTowardPen | (slot << 2));
    }
}

TEST_F(ZooEncounterGuest, MovingUpASlotIsAWalk)
{
    buildKioskPen();
    const std::vector<EntityId> ids{ placeWatcher(0, 2), placeWatcher(1, 6), placeWatcher(2, 10) };
    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);
    ASSERT_EQ(queue(), ids);

    // The front guest is let go; the two behind move up one slot each.
    ReleaseGuestInPlace(gameState(), ids[0]);
    const std::vector<EntityId> behind{ ids[1], ids[2] };
    const auto before = std::vector<CoordsXY>{ { guestWith(ids[1]).x, guestWith(ids[1]).y },
                                                { guestWith(ids[2]).x, guestWith(ids[2]).y } };
    const auto traces = traceTicks(behind, kSettleTicks);

    EXPECT_EQ(queue(), behind);
    for (size_t i = 0; i < behind.size(); i++)
    {
        const auto spot = watchingSpot(static_cast<uint8_t>(i));
        EXPECT_LE(std::abs(traces[i].back().pos.x - spot.x) + std::abs(traces[i].back().pos.y - spot.y), kArrivedWithin)
            << "guest " << i;
        EXPECT_NE(CoordsXY(traces[i].back().pos.x, traces[i].back().pos.y), before[i]) << "guest " << i << " moved up";
        EXPECT_EQ(traces[i].back().state, PeepState::watching);
    }
}

TEST_F(ZooEncounterGuest, AGuestWalksToItsSlotWithoutJumping)
{
    buildKioskPen();
    const auto id = placeWatcher(3); // slot 0 is position 0, across the tile
    const auto traces = traceTicks({ id }, kSettleTicks);

    ASSERT_EQ(queue(), std::vector<EntityId>{ id });
    const auto spot = watchingSpot(0);
    EXPECT_LE(std::abs(traces[0].back().pos.x - spot.x) + std::abs(traces[0].back().pos.y - spot.y), kArrivedWithin);
    EXPECT_NE(CoordsXY(traces[0].front().pos.x, traces[0].front().pos.y), CoordsXY(traces[0].back().pos.x, traces[0].back().pos.y));
}

TEST_F(ZooEncounterGuest, ATimedOutGuestIsReleasedWhereItStandsAndWalksOff)
{
    buildKioskPen();
    const auto id = placeWatcher(0);
    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);
    ASSERT_TRUE(isQueued(id));

    // Run to just before its 2048th tick of waiting, then past it.
    const auto waited = guestWith(id).timeInQueue;
    for (uint32_t i = waited; i + 2 < kQueueTimeoutTicks; i++)
        tick(1);
    EXPECT_TRUE(isQueued(id)) << "still waiting just before the limit";

    const auto standing = sample(id).pos;
    const auto traces = traceTicks({ id }, 40);

    EXPECT_FALSE(isQueued(id));
    EXPECT_TRUE(queue().empty());
    EXPECT_EQ(guestWith(id).currentSeat & kSeatFlagEncounter, 0);
    EXPECT_EQ(traces[0].back().state, PeepState::walking);
    EXPECT_LE(std::abs(traces[0][1].pos.x - standing.x) + std::abs(traces[0][1].pos.y - standing.y), kMaxStepPerTick)
        << "released where it stood";
}

TEST_F(ZooEncounterGuest, ARemovedGuestIsPrunedAndTheOnesBehindMoveUp)
{
    buildKioskPen();
    const std::vector<EntityId> ids{ placeWatcher(0, 2), placeWatcher(1, 6), placeWatcher(2, 10) };
    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);
    ASSERT_EQ(queue(), ids);

    guestWith(ids[0]).remove();
    const std::vector<EntityId> behind{ ids[1], ids[2] };
    traceTicks(behind, kSettleTicks);

    EXPECT_EQ(queue(), behind);
    EXPECT_EQ(PlaceOf(GetZooState(gameState()).encounters, ids[1])->slot, 0u);
    EXPECT_EQ(PlaceOf(GetZooState(gameState()).encounters, ids[2])->slot, 1u);
}

TEST_F(ZooEncounterGuest, RemovingTheHatchReleasesEveryoneWhereTheyStand)
{
    buildKioskPen();
    const std::vector<EntityId> ids{ placeWatcher(0, 2), placeWatcher(1, 6), placeWatcher(2, 10) };
    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);
    ASSERT_EQ(queue(), ids);

    // The hatch comes out: the pen's ring is broken and the kiosk is gone.
    const auto result = ScriptedParkBuilder(gameState(), *context).removeFence(kHatchPenTile, kTowardPath).finish();
    ASSERT_TRUE(result.success) << result.error;
    const auto traces = traceTicks(ids, 60);

    EXPECT_TRUE(queue().empty());
    EXPECT_TRUE(GetZooState(gameState()).encounters.kiosks.empty());
    for (size_t i = 0; i < ids.size(); i++)
    {
        EXPECT_EQ(guestWith(ids[i]).currentSeat & kSeatFlagEncounter, 0) << "guest " << i;
        EXPECT_EQ(traces[i].back().state, PeepState::walking) << "guest " << i << " walked off";
    }
}

TEST_F(ZooEncounterGuest, AGuestLeavingTheParkIsReleasedWhereItStands)
{
    buildKioskPen();
    const auto id = placeWatcher(0);
    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);
    ASSERT_TRUE(isQueued(id));

    guestWith(id).peepFlags.set(PeepFlag::leavingPark);
    const auto traces = traceTicks({ id }, 40);

    EXPECT_FALSE(isQueued(id));
    EXPECT_EQ(guestWith(id).currentSeat & kSeatFlagEncounter, 0);
    EXPECT_NE(traces[0].back().state, PeepState::watching) << "it walked on";
}

// Whatever drops a guest from the queue state (a load's sanitise, a bug), the seam frees the flagged guest too.
TEST_F(ZooEncounterGuest, AFlaggedGuestInNoQueueIsFreedBySeam)
{
    buildKioskPen();
    const auto id = placeWatcher(0, 60);
    guestWith(id).currentSeat |= kSeatFlagEncounter; // it believes it is queued; no queue holds it
    guestWith(id).currentSeat &= ~kSeatFlagAttraction;

    const auto traces = traceTicks({ id }, 120);

    EXPECT_EQ(guestWith(id).currentSeat & kSeatFlagEncounter, 0);
    // It walked on (and may then have stopped to look at the pen again, as any passer-by does).
    EXPECT_TRUE(std::any_of(traces[0].begin(), traces[0].end(), [](const Sample& s) { return s.state == PeepState::walking; }));
}

TEST_F(ZooEncounterGuest, AQueuedGuestSaysWhatItWaitsFor)
{
    buildKioskPen(kZebraId);
    const auto id = placeWatcher(0);
    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);
    ASSERT_TRUE(isQueued(id));

    EXPECT_EQ(ActionText(guestWith(id)), "Waiting to feed the zebras");
    EXPECT_EQ(ActionText(guestWith(id), true), "Guests waiting to feed the zebras");
}

TEST_F(ZooEncounterGuest, ACapybaraKioskIsAMeeting)
{
    buildKioskPen("zoo.animal.capybara");
    const auto id = placeWatcher(0);
    for (uint32_t i = 0; i < kSettleTicks; i++)
        tick(1);
    ASSERT_TRUE(isQueued(id));

    EXPECT_EQ(ActionText(guestWith(id)), "Waiting to meet the capybaras");
}

TEST_F(ZooEncounterGuest, AGuestHeadingForTheKioskPenGoesToTheKioskEdge)
{
    buildKioskPen();
    // Only the hatch's edge is offered to a willing guest, though the whole north fence faces the path.
    auto* guest = Guest::generate(tileCentre({ 8, 3 }));
    ASSERT_NE(guest, nullptr);
    guest->outsideOfPark = false;
    ASSERT_EQ(guest->place(TileCoordsXYZ(tileCentre({ 8, 3 })), true).error, GameActions::Status::ok);
    guest->cashInPocket = kRichCash;
    guest->happiness = kHappy;
    guest->happinessTarget = kHappy;

    std::vector<Sim::AttractionCandidate> candidates;
    for (auto* provider : context->GetSimModules().attractions().providers())
        provider->appendCandidates(gameState(), *guest, candidates);

    ASSERT_FALSE(candidates.empty());
    EXPECT_EQ(candidates.front().goalTile, kiosk.pathTile);
    EXPECT_EQ(candidates.front().goalEdge, kTowardPen);

    // A broke guest is offered the nearest fence edge instead.
    guest->cashInPocket = 0;
    candidates.clear();
    for (auto* provider : context->GetSimModules().attractions().providers())
        provider->appendCandidates(gameState(), *guest, candidates);
    ASSERT_FALSE(candidates.empty());
    EXPECT_NE(candidates.front().goalTile, kiosk.pathTile);
}

// The pure queue rules: no map, no guest.
namespace
{
    constexpr KioskKey kKeyA{ { 6, 4 }, 14, 3 };
    constexpr KioskKey kKeyB{ { 8, 4 }, 14, 3 };

    EntityId Id(uint16_t n)
    {
        return EntityId::FromUnderlying(n);
    }

    EncounterState Queued(std::initializer_list<uint16_t> ids, const KioskKey& key = kKeyA)
    {
        EncounterState state;
        for (const auto id : ids)
            state = WithGuestQueued(std::move(state), key, Id(id));
        return state;
    }
} // namespace

TEST(ZooEncounterQueue, GuestsJoinAtTheBackOfTheLineInOrder)
{
    const auto state = Queued({ 10, 11, 12 });

    const auto* record = FindRecord(state, kKeyA);
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->queue, (std::vector<EntityId>{ Id(10), Id(11), Id(12) }));
    EXPECT_EQ(PlaceOf(state, Id(11)), (std::optional<QueuePlace>{ QueuePlace{ kKeyA, 1 } }));
    EXPECT_EQ(PlaceOf(state, Id(99)), std::nullopt);
}

TEST(ZooEncounterQueue, AFifthGuestDoesNotFit)
{
    const auto state = Queued({ 1, 2, 3, 4 });

    EXPECT_FALSE(HasQueueRoom(state, kKeyA));
    EXPECT_EQ(WithGuestQueued(state, kKeyA, Id(5)), state);
    EXPECT_TRUE(HasQueueRoom(state, kKeyB)) << "another kiosk has its own line";
}

TEST(ZooEncounterQueue, AGuestIsInOneLineAtATime)
{
    const auto state = Queued({ 1, 2 });

    EXPECT_EQ(WithGuestQueued(state, kKeyA, Id(2)), state);
    EXPECT_EQ(WithGuestQueued(state, kKeyB, Id(2)), state);
}

TEST(ZooEncounterQueue, RecordsStayInKeyOrder)
{
    auto state = Queued({ 1 }, kKeyB);
    state = WithGuestQueued(std::move(state), kKeyA, Id(2));

    ASSERT_EQ(state.kiosks.size(), 2u);
    EXPECT_EQ(state.kiosks[0].key, kKeyA);
    EXPECT_EQ(state.kiosks[1].key, kKeyB);
    EXPECT_NO_THROW(ValidateEncounterState(state));
}

TEST(ZooEncounterQueue, LeavingMovesTheOnesBehindUpAndFreesTheLastSlot)
{
    const auto state = WithoutGuest(Queued({ 1, 2, 3, 4 }), Id(2));

    EXPECT_EQ(FindRecord(state, kKeyA)->queue, (std::vector<EntityId>{ Id(1), Id(3), Id(4) }));
    EXPECT_TRUE(HasQueueRoom(state, kKeyA));
    EXPECT_FALSE(IsQueued(state, Id(2)));
    EXPECT_EQ(PlaceOf(state, Id(4))->slot, 2u);
}

TEST(ZooEncounterQueue, AnEmptyIdleKioskLosesItsRecordButAHostedOneKeepsIt)
{
    EXPECT_TRUE(WithoutGuest(Queued({ 1 }), Id(1)).kiosks.empty());

    auto hosted = Queued({ 1 });
    hosted.kiosks[0].host = Id(50);
    const auto after = WithoutGuest(std::move(hosted), Id(1));
    ASSERT_EQ(after.kiosks.size(), 1u);
    EXPECT_TRUE(after.kiosks[0].queue.empty());
    EXPECT_EQ(after.kiosks[0].host, Id(50));
}

TEST(ZooEncounterQueue, LeavingWhenNotQueuedChangesNothing)
{
    const auto state = Queued({ 1, 2 });
    EXPECT_EQ(WithoutGuest(state, Id(77)), state);
}

TEST(ZooEncounterQueue, ThePatienceRunsOutAtTheLimit)
{
    EXPECT_FALSE(HasQueueTimedOut(0));
    EXPECT_FALSE(HasQueueTimedOut(kQueueTimeoutTicks - 1));
    EXPECT_TRUE(HasQueueTimedOut(kQueueTimeoutTicks));
    EXPECT_EQ(kQueueTimeoutTicks, 2048);
}

TEST(ZooEncounterQueue, TheFourSlotsAreTheFourWatchingPositionsOfTheEdgeFrontFirst)
{
    for (Direction edge = 0; edge < 4; edge++)
    {
        for (size_t slot = 0; slot < kMaxKioskQueue; slot++)
            EXPECT_EQ(QueueSlotVar37(edge, slot), edge | (slot << 2)) << "edge " << int(edge) << " slot " << slot;
    }
}
