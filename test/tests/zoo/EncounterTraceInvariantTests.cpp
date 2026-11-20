/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M23a step 12: the encounter trace invariants, first against synthetic teleport traces they must reject, then as
// permanent guards over full sessions.

#include "EncounterTraceInvariants.h"

#include <gtest/gtest.h>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr CoordsXY kSpot{ 200, 100 };

    GuestSample Standing(uint32_t tick)
    {
        return { tick, kSpot, true, true, false, true, 5, kSpot };
    }

    // A guest walking in from the left to its slot's spot at 2 units a tick, then standing on it.
    GuestTrace ArrivingGuest()
    {
        GuestTrace trace;
        for (uint32_t i = 0; i < 5; i++)
            trace.push_back({ i, { kSpot.x - 2 * (5 - static_cast<int32_t>(i)), kSpot.y }, true, true, false, false, 5, kSpot });
        for (uint32_t i = 5; i < 8; i++)
            trace.push_back(Standing(i));
        return trace;
    }

    KeeperTrace WalkingKeeper()
    {
        KeeperTrace trace;
        for (uint32_t i = 0; i < 6; i++)
            trace.push_back({ i, { 100 + 3 * static_cast<int32_t>(i), 60 }, true });
        return trace;
    }

    bool Mentions(const std::vector<std::string>& violations, const std::string& what)
    {
        return std::any_of(violations.begin(), violations.end(), [&](const std::string& v) {
            return v.find(what) != std::string::npos;
        });
    }
} // namespace

TEST(ZooEncounterTraceInvariants, ACleanSyntheticTracePasses)
{
    EXPECT_TRUE(GuestViolations(ArrivingGuest()).empty());
    EXPECT_TRUE(KeeperViolations(WalkingKeeper()).empty());
}

TEST(ZooEncounterTraceInvariants, ASyntheticTeleportedGuestIsCaught)
{
    auto trace = ArrivingGuest();
    for (size_t i = 3; i < trace.size(); i++)
        trace[i].position.x += 60; // from tick 3 it is 60 units further on
    EXPECT_TRUE(Mentions(GuestViolations(trace), "moved")) << "a 60-unit step in one tick";
}

TEST(ZooEncounterTraceInvariants, ASyntheticOneTickInvisibleQueuedGuestIsCaught)
{
    auto trace = ArrivingGuest();
    trace[2].visible = false;
    EXPECT_TRUE(Mentions(GuestViolations(trace), "hidden")) << "queued and invisible for a tick";

    auto meeting = ArrivingGuest();
    meeting[6].meeting = true;
    meeting[6].visible = false;
    EXPECT_TRUE(Mentions(GuestViolations(meeting), "hidden")) << "meeting and invisible for a tick";
}

TEST(ZooEncounterTraceInvariants, ASyntheticStateChangeAwayFromTheSlotIsCaught)
{
    auto early = ArrivingGuest();
    early[1].standing = true; // standing 8 units short of the spot
    EXPECT_TRUE(Mentions(GuestViolations(early), "standing")) << "arrived 8 units from its slot";

    auto left = ArrivingGuest();
    left[6].standing = false; // starts walking again with no new slot
    EXPECT_TRUE(Mentions(GuestViolations(left), "walking")) << "set off with no slot to go to";

    auto moved = ArrivingGuest();
    moved[6].var37 = 6;
    moved[6].standing = false;
    moved[6].slotSpot = { kSpot.x + 4, kSpot.y };
    moved[7].var37 = 6;
    moved[7].standing = false;
    moved[7].slotSpot = { kSpot.x + 4, kSpot.y };
    EXPECT_TRUE(GuestViolations(moved).empty()) << "a guest sent to the next slot walks off its old one";
}

TEST(ZooEncounterTraceInvariants, AGuestThatLeftTheLineMayStopOrHideWithoutAViolationOfTheQueueRules)
{
    auto trace = ArrivingGuest();
    for (size_t i = 6; i < trace.size(); i++)
    {
        trace[i].queued = false;
        trace[i].standing = false;
    }
    EXPECT_TRUE(GuestViolations(trace).empty()) << "queue rules stop at the line";
    trace[7].position.x += 40;
    EXPECT_TRUE(Mentions(GuestViolations(trace), "moved")) << "but it still may not teleport";
}

TEST(ZooEncounterTraceInvariants, ASyntheticKeeperJumpIsCaught)
{
    auto jumped = WalkingKeeper();
    jumped[4].position.x += 50;
    EXPECT_TRUE(Mentions(KeeperViolations(jumped), "moved"));

    auto hidden = WalkingKeeper();
    hidden[3].visible = false;
    EXPECT_TRUE(Mentions(KeeperViolations(hidden), "hidden"));
}

namespace
{
    constexpr uint32_t kSessionLimit = kEncounterArriveTicks + 4 * (Zoo::kSessionTicks + 400);
    constexpr uint32_t kTeardownTicks = 200;
} // namespace

// The permanent guards: the real queue, keeper and animal, every tick recorded and held to the invariants.
class ZooEncounterTrace : public ZooEncounterFlowFixture
{
protected:
    struct Scene
    {
        EntityId keeper;
        std::vector<EntityId> guests;
    };

    Scene buildScene(uint8_t guests)
    {
        buildPens({ {} });
        Scene scene;
        scene.guests = queueGuests(0, guests);
        auto* hired = hireKeeper(kKeeperStart);
        EXPECT_NE(hired, nullptr);
        scene.keeper = hired == nullptr ? EntityId::GetNull() : hired->id;
        return scene;
    }

    EncounterTraceRecorder recorderFor(const Scene& scene)
    {
        return { gameState(), *pens[0].kiosk, scene.guests, scene.keeper };
    }

    // Ticks while `keepGoing`, recording every tick, until `limit`.
    template<typename Pred>
    uint32_t recordWhile(EncounterTraceRecorder& recorder, uint32_t& clock, Pred keepGoing, uint32_t limit)
    {
        uint32_t ticks = 0;
        for (; ticks < limit && keepGoing(); ticks++)
        {
            tick(1);
            recorder.record(clock++);
        }
        return ticks;
    }

    bool hasServed(const Scene& scene)
    {
        return zoo().encounters.totals.sold >= scene.guests.size(); // sessions completed, not merely paid
    }
};

TEST_F(ZooEncounterTrace, FourGuestsFourSessionsHoldEveryInvariant)
{
    const auto scene = buildScene(4);
    auto recorder = recorderFor(scene);
    uint32_t clock = 0;
    const auto ticks = recordWhile(recorder, clock, [&] { return !hasServed(scene); }, 4 * kSessionLimit);
    ASSERT_LT(ticks, 4 * kSessionLimit) << "not every guest had its encounter";
    EXPECT_EQ(zoo().encounters.totals.sold, 4u);
    EXPECT_GE(recorder.animalsTraced(), 1u);
    recordWhile(recorder, clock, [] { return true; }, 120); // and a stretch after the last guest is let go
    const auto violations = recorder.violations();
    EXPECT_TRUE(violations.empty()) << violations.size() << " violations, first: " << violations.front();
    for (size_t i = 0; i < scene.guests.size(); i++)
    {
        const auto& trace = recorder.guestTrace(i);
        EXPECT_TRUE(std::any_of(trace.begin(), trace.end(), [](const GuestSample& s) { return s.meeting; }))
            << "guest " << i << " was traced meeting";
    }
}

TEST_F(ZooEncounterTrace, ATeardownMidSessionHoldsEveryInvariant)
{
    const auto scene = buildScene(2);
    auto recorder = recorderFor(scene);
    uint32_t clock = 0;
    const auto reachedMiddle = [&] { return phase(0) == Zoo::EncounterPhase::inSession && record(0)->phaseTicks >= 100; };
    ASSERT_LT(recordWhile(recorder, clock, [&] { return !reachedMiddle(); }, kSessionLimit), kSessionLimit);

    removeWall(pens[0].hatchTile, kEncounterTowardPath);
    recordWhile(recorder, clock, [] { return true; }, kTeardownTicks);

    EXPECT_EQ(record(0), nullptr) << "no kiosk, no record";
    const auto violations = recorder.violations();
    EXPECT_TRUE(violations.empty()) << violations.size() << " violations, first: " << violations.front();
}
