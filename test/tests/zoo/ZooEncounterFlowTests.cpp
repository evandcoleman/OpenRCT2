/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M23a step 11 (D-3310..D-3314, D-3318, D-3338): the encounter session end to end, with the real queue, keeper and
// animal. A zebra pen, a hatch on its fence, a footpath, a keeper and guests set up by editing entities (cash and
// happiness), as in ZooEncounterKeeper. The acceptance fixtures:
//   GuestsQueuePayAndSmile       four willing guests, four sessions, the finance row, the happiness and the thought
//   OveruseLowersWelfareInsideTheCap, OpenKioskRaisesAttraction
//   TeardownReleasesInPlace      hatch removed, pen broken, animal escaped: per-tick traces, no charge after the abort
//   NoMoneyParkIsFree, SaveMidSessionAndReloadMatches

#include "AnimalMotionInvariants.h"
#include "SaveReloadCheck.h"
#include "ZooEncounterFixture.h"

#include <array>
#include <gtest/gtest.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/zoo/encounter/EncounterKiosk.h>
#include <openrct2/zoo/encounter/EncounterRules.h>
#include <openrct2/zoo/guest/EnclosureAttractionProvider.h>
#include <openrct2/zoo/welfare/Welfare.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr money64 kZebraPrice = 30; // data/zoo/objects/zoo.animal.zebra: feed, £3
    constexpr uint32_t kSessionLimitTicks = kEncounterArriveTicks + 3 * (kSessionTicks + 400);

    bool HasThought(const Guest& guest, PeepThoughtType type, ObjectEntryIndex species)
    {
        return std::any_of(guest.thoughts.begin(), guest.thoughts.end(), [&](const PeepThought& thought) {
            return thought.type == type && thought.item == species;
        });
    }

    bool IsServed(const ZooState& zoo, EntityId guest)
    {
        return std::binary_search(zoo.encounters.servedGuests.begin(), zoo.encounters.servedGuests.end(), guest);
    }
} // namespace

class ZooEncounterFlow : public ZooEncounterFlowFixture
{
protected:
    // One hatch pen, a keeper hired next to it and `guests` guests queued; the keeper's id and the guests'.
    struct Scene
    {
        EntityId keeper;
        std::vector<EntityId> guests;
    };

    Scene buildScene(uint8_t guests, bool noMoney = false)
    {
        buildPens({ {} }, noMoney);
        Scene scene;
        scene.guests = queueGuests(0, guests);
        auto* hired = hireKeeper(kKeeperStart);
        EXPECT_NE(hired, nullptr);
        scene.keeper = hired == nullptr ? EntityId::GetNull() : hired->id;
        return scene;
    }
};

TEST_F(ZooEncounterFlow, GuestsQueuePayAndSmile)
{
    const auto scene = buildScene(4);
    // The guests were placed at kEncounterHappy; joining the line has already added the pen's own view satisfaction.
    const auto rowBefore = encountersRow();

    StepWatch keeperWatch("keeper", kMaxKeeperStepPerTick);
    std::vector<StepWatch> guestWatches(scene.guests.size(), StepWatch("guest", kMaxGuestStepPerTick));
    std::vector<EntityId> sessionOrder;
    for (uint32_t t = 0; t < 4 * kSessionLimitTicks && zoo().encounters.totals.sold < scene.guests.size(); t++)
    {
        tick(1);
        keeperWatch.observe(&keeper(scene.keeper), t);
        for (size_t i = 0; i < scene.guests.size(); i++)
            guestWatches[i].observe(&guest(scene.guests[i]), t);
        if (phase(0) == EncounterPhase::inSession && record(0)->phaseTicks == 0)
            sessionOrder.push_back(record(0)->queue.front());
    }

    ASSERT_EQ(zoo().encounters.totals.sold, scene.guests.size()) << "not every guest had its encounter";
    ASSERT_EQ(zoo().encounters.servedGuests.size(), scene.guests.size());
    EXPECT_EQ(zoo().encounters.totals.sold, 4u);
    EXPECT_EQ(sessionOrder.size(), 4u) << "one session each";
    EXPECT_EQ(encountersRow() - rowBefore, 4 * kZebraPrice) << "the finance row books exactly four prices";
    tick(300); // the guests' happiness follows its target
    for (size_t i = 0; i < scene.guests.size(); i++)
    {
        const auto& g = guest(scene.guests[i]);
        EXPECT_GT(g.happinessTarget, kEncounterHappy) << "guest " << i << " wants to be happier";
        EXPECT_GT(g.happiness, kEncounterHappy) << "guest " << i << " is happier than before it queued";
        EXPECT_TRUE(HasThought(g, PeepThoughtType::animalEncounter, zebra)) << "guest " << i << " has the thought";
        EXPECT_EQ(g.cashInPocket, kEncounterRichCash - kZebraPrice) << "guest " << i << " paid once";
        EXPECT_TRUE(IsServed(zoo(), g.id));
        EXPECT_TRUE(guestWatches[i].violations().empty()) << guestWatches[i].violations().front();
    }
    EXPECT_TRUE(keeperWatch.violations().empty()) << keeperWatch.violations().front();
    EXPECT_GE(zoo().encounters.totals.hostTicks, 4u * kSessionTicks - 4);
}

TEST(ZooEncounterEffects, AnEncounterLiftsTheHappinessTargetByFortyAndStopsAtTheTop)
{
    EXPECT_EQ(HappinessAfterEncounter(100), 140);
    EXPECT_EQ(HappinessAfterEncounter(215), 255);
    EXPECT_EQ(HappinessAfterEncounter(255), 255);
}

TEST_F(ZooEncounterFlow, TheServingAnimalWalksToTheSpotWithoutATeleportAndFacesTheGuest)
{
    const auto scene = buildScene(1);
    AnimalMotionTrace trace;
    std::optional<EntityId> serving;
    bool wasMeeting = false;
    for (uint32_t t = 0; t < kSessionLimitTicks; t++)
    {
        tick(1);
        if (!serving.has_value() && phase(0) == EncounterPhase::waitingForAnimal)
            serving = record(0)->animal;
        if (serving.has_value())
        {
            const auto* animal = animalById(*serving);
            trace.push_back(SampleOf(t, *animal));
            wasMeeting = wasMeeting || animal->state == AnimalState::meeting;
            if (animal->state == AnimalState::meeting && phase(0) == EncounterPhase::inSession)
                break;
        }
    }
    ASSERT_TRUE(serving.has_value()) << "no animal was sent";
    ASSERT_TRUE(wasMeeting) << "it never arrived";
    const auto& animal = *animalById(*serving);
    const auto& kiosk = *pens[0].kiosk;
    EXPECT_EQ(CoordsXY(animal.x, animal.y), kiosk.spot) << "it stands on the spot";
    EXPECT_EQ(animal.orientation, kiosk.facing << 3) << "facing the guest";
    EXPECT_EQ(animal.anim, AnimalAnimation::eat) << "a feed session plays eat";
    const auto violations = MotionViolations(trace, { kMaxAnimalStepPerTick });
    EXPECT_TRUE(violations.empty()) << violations.front();
    EXPECT_GT(trace.size(), 20u) << "a real walk, not a hop";

    // And its session ends: the animal's day count goes up on the tick the sale is booked, and it is let go in place.
    const auto serverId = *serving;
    const auto at = animalById(serverId)->getLocation();
    ASSERT_LT(until([&] { return zoo().encounters.totals.sold == 1; }, kSessionTicks + 10), kSessionTicks + 10);
    EXPECT_EQ(animalById(serverId)->encountersToday, 1);
    EXPECT_EQ(animalById(serverId)->getLocation(), at) << "it stays where it stood";
    EXPECT_FALSE(animalById(serverId)->isInEncounter());
    (void)scene;
}

TEST_F(ZooEncounterFlow, AGuestWhoCannotBeServedInTimeIsReleasedUnpaidAfter1024Ticks)
{
    const auto scene = buildScene(1);
    ASSERT_LT(until([&] { return phase(0) == EncounterPhase::waitingForAnimal; }, kEncounterArriveTicks), kEncounterArriveTicks);
    const auto servingId = record(0)->animal;
    // The animal is held where it is, so it never reaches the spot.
    const auto stuckAt = animalById(servingId)->getLocation();
    uint32_t waited = 0;
    while (phase(0) == EncounterPhase::waitingForAnimal && waited < kAnimalWaitTicks + 50)
    {
        tick(1);
        animalById(servingId)->moveTo(stuckAt);
        waited++;
    }
    EXPECT_NEAR(waited, kAnimalWaitTicks, 3) << "abandoned at the limit";
    EXPECT_EQ(encountersRow(), 0) << "unpaid";
    EXPECT_EQ(guest(scene.guests[0]).cashInPocket, kEncounterRichCash);
    EXPECT_FALSE(IsQueued(zoo().encounters, scene.guests[0]));
    EXPECT_FALSE(animalById(servingId)->isInEncounter());
    EXPECT_FALSE(IsServed(zoo(), scene.guests[0]));
}

TEST_F(ZooEncounterFlow, ServedGuestsWhoHaveLeftArePrunedAtDayStart)
{
    const auto scene = buildScene(1);
    ASSERT_LT(until([&] { return zoo().encounters.totals.sold > 0; }, kSessionLimitTicks), kSessionLimitTicks);
    ASSERT_TRUE(IsServed(zoo(), scene.guests[0]));
    guest(scene.guests[0]).remove();
    tickDays(1);
    EXPECT_TRUE(zoo().encounters.servedGuests.empty());
}

// The overuse rule (D-3314). A day lasts about 530 ticks and a session 384, so 20 sessions a day cannot be played out
// through the queue: the day's count is set on the pen's zebras while its kiosk is open, as the sessions would leave it
// (the flow itself is GuestsQueuePayAndSmile). Pen A is driven; pen B, the same pen, is the control.
class ZooEncounterOveruse : public ZooEncounterFlowFixture
{
protected:
    static constexpr uint8_t kSessionsPerZebraPerDay = 10; // 20 a day over two zebras; the allowance is 6 each
    static constexpr uint32_t kNeedsPeriod = 128;

    void driveDay(const KioskPen& pen)
    {
        if (!HasOpenKiosk(zoo(), pen.id))
            return;
        for (auto* animal : animalsOf(pen))
            animal->encountersToday = kSessionsPerZebraPerDay;
    }

    // Both pens' zebras get the same needs, then each runs one needs update: only the stress can tell them apart.
    void settleNeeds()
    {
        for (auto* animal : EntityList<Animal>())
        {
            animal->fullness = animal->thirst = animal->space = animal->enrichment = 220;
            animal->health = animal->habitat = animal->social = 220;
        }
        tick(kNeedsPeriod);
    }

    double meanWelfare(const KioskPen& pen)
    {
        const auto animals = animalsOf(pen);
        int32_t total = 0;
        for (const auto* animal : animals)
            total += animal->welfare;
        return static_cast<double>(total) / static_cast<double>(animals.size());
    }
};

TEST_F(ZooEncounterOveruse, OveruseLowersWelfareInsideTheCap)
{
    buildPens({ { kPenWest, true }, { kPenWest + 8, true } });
    for (int day = 0; day < 3; day++)
    {
        driveDay(pens[0]);
        driveDay(pens[1]);
        // Only pen A is used: B's zebras keep their count at 0.
        for (auto* animal : animalsOf(pens[1]))
            animal->encountersToday = 0;
        tickDays(1);
    }
    for (const auto* animal : animalsOf(pens[0]))
        EXPECT_EQ(animal->stress, kMaxStress) << "three days of 10 sessions against an allowance of 6";
    for (const auto* animal : animalsOf(pens[1]))
        EXPECT_EQ(animal->stress, 0);

    settleNeeds();
    const auto drop = meanWelfare(pens[1]) - meanWelfare(pens[0]);
    EXPECT_GE(drop, 1.0) << "the used pen is worse off";
    EXPECT_LE(drop, kMaxStress) << "by at most the stress cap";
    for (const auto* animal : animalsOf(pens[0]))
    {
        EXPECT_LE(animal->welfare, ComputeWelfare(animal->needs()).cap) << "never above the D-1001 cap";
        EXPECT_LE(animal->welfare, animal->welfareBreakdown().cap);
    }

    // Take the hatch away (the fence goes back in its place): no more sessions, and five quiet days bring the stress
    // back to nothing (-8 a day).
    swapHatchForFence(0);
    for (int day = 0; day < 5; day++)
    {
        driveDay(pens[0]); // the kiosk is gone: this sets nothing
        tickDays(1);
    }
    for (const auto* animal : animalsOf(pens[0]))
        EXPECT_EQ(animal->stress, 0) << "recovered";
    settleNeeds();
    EXPECT_NEAR(meanWelfare(pens[0]), meanWelfare(pens[1]), 1.0) << "and the welfare with it";
}

class ZooEncounterAttraction : public ZooEncounterFlowFixture
{
protected:
    EnclosureAttractionProvider provider()
    {
        return EnclosureAttractionProvider([this](ObjectEntryIndex index) {
            return context->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        });
    }

    // Every zebra at full welfare and no dung about, so the pen pleases and the pens are the same.
    void pleaseThePens()
    {
        clearDung();
        for (auto* animal : EntityList<Animal>())
            animal->welfare = 255;
    }

    int32_t ratingPoints()
    {
        return context->GetSimModules().attractionContribution(gameState()).ratingPoints;
    }
};

TEST_F(ZooEncounterAttraction, OpenKioskRaisesAttraction)
{
    // Twin pens in one park, one with a hatch: the same view, a tenth better.
    buildPens({ { kPenWest, true }, { kPenWest + 8, false } });
    pleaseThePens();
    const auto guestId = placeWatcher(0, 0, 200);
    auto& watcher = guest(guestId);
    const auto viewFrom = [&](size_t penIndex) {
        const auto pathTile = TileCoordsXYZ{ pens[penIndex].spec.west + 2, 3, pens[0].kiosk->pathTile.z };
        watcher.nextLoc = pathTile.toCoordsXYZ();
        watcher.var37 = kEncounterTowardPen;
        return provider().viewSatisfaction(
            gameState(), { Sim::AttractionKind::enclosure, pens[penIndex].id.ToUnderlying() }, watcher);
    };
    const auto plain = viewFrom(1);
    ASSERT_GT(plain, 0) << "a pleasing pen";
    EXPECT_EQ(viewFrom(0), plain * 110 / 100) << "an open kiosk is worth a tenth more";
}

TEST_F(ZooEncounterAttraction, TheKioskRaisesTheRatingAndAClosedOneChangesNothing)
{
    const auto pointsWith = [&](bool hasHatch, bool closed) {
        buildPens({ { kPenWest, hasHatch } });
        pleaseThePens();
        if (closed)
        {
            for (auto* animal : EntityList<Animal>())
                animal->condition = AnimalCondition::ill; // no eligible animal: the kiosk is closed (D-3311)
        }
        return ratingPoints();
    };
    const auto without = pointsWith(false, false);
    const auto open = pointsWith(true, false);
    const auto closed = pointsWith(true, true);
    const auto closedWithout = pointsWith(false, true);
    ASSERT_GT(without, 0);
    EXPECT_GT(open, without) << "the open kiosk raises the pen's rating contribution";
    EXPECT_EQ(closed, closedWithout) << "a closed kiosk changes nothing";
}

TEST_F(ZooEncounterAttraction, AnOpenKioskIsDerivedNotSaved)
{
    buildPens({ { kPenWest, true } });
    pleaseThePens();
    EXPECT_TRUE(HasOpenKiosk(zoo(), pens[0].id));
    for (auto* animal : EntityList<Animal>())
        animal->condition = AnimalCondition::injured;
    EXPECT_FALSE(HasOpenKiosk(zoo(), pens[0].id)) << "it follows the animals the moment they are unfit";
}

class ZooEncounterTeardown : public ZooEncounterFlow
{
protected:
    struct Watches
    {
        StepWatch guest{ "guest", kMaxGuestStepPerTick };
        StepWatch animal{ "animal", kMaxAnimalStepPerTick };
        StepWatch keeper{ "keeper", kMaxKeeperStepPerTick };
    };

    struct Running
    {
        Scene scene;
        EntityId animal;
    };

    // Builds the scene and ticks to the middle of the one session, watching everyone's steps on the way.
    Running runToTheMiddleOfASession(Watches& watches)
    {
        Running running{ buildScene(1), EntityId::GetNull() };
        uint32_t t = 0;
        const auto watch = [&] {
            watches.guest.observe(&guest(running.scene.guests[0]), t);
            watches.keeper.observe(&keeper(running.scene.keeper), t);
            if (!running.animal.IsNull())
                watches.animal.observe(animalById(running.animal), t);
            t++;
        };
        for (; t < kSessionLimitTicks && !(phase(0) == EncounterPhase::inSession && record(0)->phaseTicks >= 100);)
        {
            tick(1);
            if (running.animal.IsNull() && record(0) != nullptr && !record(0)->animal.IsNull())
                running.animal = record(0)->animal;
            watch();
        }
        EXPECT_EQ(phase(0), EncounterPhase::inSession) << "the session never reached its middle";
        EXPECT_EQ(encountersRow(), kZebraPrice) << "the guest has paid";
        return running;
    }

    // After the cause: everyone is let go where they stand. Traces stay clean, and nothing is charged or earned.
    void expectReleasedInPlace(Watches& watches, const Running& running, uint32_t ticks = 200)
    {
        const auto id = running.scene.guests[0];
        uint32_t t = 100000;
        tick(1); // the pass that notices
        watches.guest.observe(&guest(id), t++);
        const auto rowAtAbort = encountersRow();
        const auto servedBefore = zoo().encounters.totals.sold;
        const auto targetBefore = guest(id).happinessTarget;
        for (uint32_t i = 0; i < ticks; i++)
        {
            tick(1);
            watches.guest.observe(&guest(id), t);
            watches.keeper.observe(&keeper(running.scene.keeper), t);
            if (const auto* animal = animalById(running.animal); animal != nullptr)
                watches.animal.observe(animal, t);
            t++;
        }
        EXPECT_NE(phase(0), EncounterPhase::inSession);
        EXPECT_EQ(encountersRow(), rowAtAbort) << "no charge after the abort";
        EXPECT_EQ(encountersRow(), kZebraPrice) << "and no refund";
        EXPECT_EQ(zoo().encounters.totals.sold, servedBefore) << "the session did not complete";
        EXPECT_FALSE(IsQueued(zoo().encounters, id));
        EXPECT_EQ(guest(id).currentSeat & kSeatFlagEncounter, 0);
        EXPECT_LE(guest(id).happinessTarget, targetBefore) << "no encounter effect";
        EXPECT_FALSE(HasThought(guest(id), PeepThoughtType::animalEncounter, zebra));
        if (const auto* animal = animalById(running.animal); animal != nullptr)
            EXPECT_FALSE(animal->isInEncounter());
        for (const auto* watch : { &watches.guest, &watches.animal, &watches.keeper })
            EXPECT_TRUE(watch->violations().empty()) << watch->violations().front();
    }
};

TEST_F(ZooEncounterTeardown, RemovingTheHatchReleasesEveryoneInPlace)
{
    Watches watches;
    const auto running = runToTheMiddleOfASession(watches);

    removeWall(pens[0].hatchTile, kEncounterTowardPath);
    expectReleasedInPlace(watches, running);
    EXPECT_EQ(record(0), nullptr) << "no kiosk, no record";
}

TEST_F(ZooEncounterTeardown, BreakingThePenReleasesEveryoneInPlace)
{
    Watches watches;
    const auto running = runToTheMiddleOfASession(watches);

    removeWall({ pens[0].spec.west, kPenTop }, kEncounterTowardPath); // a plain fence on the pen's north side
    expectReleasedInPlace(watches, running);
}

TEST_F(ZooEncounterTeardown, TheServingAnimalEscapingReleasesEveryoneInPlace)
{
    Watches watches;
    const auto running = runToTheMiddleOfASession(watches);

    auto* animal = animalById(running.animal);
    animal->enclosure = EnclosureId::GetNull(); // it is out: not housed any more, where it stands
    animal->homeTile = { pens[0].spec.west + 1, kPenTop + 1 };
    expectReleasedInPlace(watches, running);
}

// The guest paid when the session started, so a lost session still counts as its encounter this visit: the line
// refuses it, and no second payment is possible however the session ended (review P1).
TEST_F(ZooEncounterTeardown, APaidGuestWhoseSessionWasAbortedCannotQueueAgain)
{
    Watches watches;
    const auto running = runToTheMiddleOfASession(watches);
    const auto id = running.scene.guests[0];

    for (auto* animal : EntityList<Animal>())
        animal->condition = AnimalCondition::ill; // the pen closes: the session cannot go on
    expectReleasedInPlace(watches, running);
    EXPECT_TRUE(std::binary_search(zoo().encounters.servedGuests.begin(), zoo().encounters.servedGuests.end(), id))
        << "it paid, so it is served";

    for (auto* animal : EntityList<Animal>())
        animal->condition = AnimalCondition::none; // the pen reopens
    ASSERT_TRUE(HasOpenKiosk(zoo(), pens[0].id));
    const auto& kiosk = *pens[0].kiosk;
    const auto standAtTheKiosk = [&](Guest& g) {
        g.nextLoc = kiosk.pathTile.toCoordsXYZ();
        g.var37 = static_cast<uint8_t>(kEncounterTowardPen);
        g.cashInPocket = kEncounterRichCash;
        g.happiness = kEncounterHappy;
    };
    auto& paid = guest(id);
    standAtTheKiosk(paid);
    EXPECT_FALSE(TryQueueGuest(gameState(), paid)) << "a paid guest must not join the line again";
    EXPECT_FALSE(IsQueued(zoo().encounters, id));

    // Control: the same spot and the same pocket let a guest who has not paid join, so the refusal above is the mark.
    auto& fresh = guest(placeWatcher(0, 0));
    standAtTheKiosk(fresh);
    EXPECT_TRUE(TryQueueGuest(gameState(), fresh));
}

TEST_F(ZooEncounterFlow, NoMoneyParkIsFree)
{
    const auto scene = buildScene(2, /*noMoney*/ true);
    const auto rowBefore = encountersRow();
    ASSERT_LT(
        until([&] { return zoo().encounters.totals.sold == scene.guests.size(); }, 3 * kSessionLimitTicks),
        3 * kSessionLimitTicks);
    EXPECT_EQ(encountersRow(), rowBefore) << "nothing booked";
    for (const auto id : scene.guests)
    {
        EXPECT_EQ(guest(id).cashInPocket, kEncounterRichCash) << "nothing paid";
        EXPECT_TRUE(HasThought(guest(id), PeepThoughtType::animalEncounter, zebra));
    }
    EXPECT_EQ(zoo().encounters.totals.sold, 2u);
}

// A save mid-session. What a park file keeps: the animal's state, destination and facing (the entities chunk), its
// day count and stress, the kiosk's phase, clock, host, animal and queue, the served set and totals (the zoo chunk),
// and the guests and the keeper. Not saved: nothing the session reads. So the reloaded run is expected to equal the
// uninterrupted one tick for tick, entity checksum included.
class ZooEncounterSave : public ZooEncounterFlow
{
protected:
    struct Sample
    {
        ParkSample park;
        EncounterState encounters;
        money64 row{};
        bool operator==(const Sample&) const = default;
    };

    Sample sample()
    {
        return { SamplePark(gameState()), zoo().encounters, encountersRow() };
    }

    // Saves now, runs `ticks` ticks, reloads and runs them again: every tick must match.
    void expectReloadMatches(uint32_t ticks)
    {
        MemoryStream saved;
        ParkFileExporter().Export(gameState(), saved, kParkFileNetCompressionLevel);
        saved.SetPosition(0);
        std::vector<Sample> straight;
        for (uint32_t t = 0; t < ticks; t++)
        {
            gameStateUpdateLogic();
            straight.push_back(sample());
        }
        ASSERT_TRUE(context->LoadParkFromStream(&saved, ""));
        for (uint32_t t = 0; t < ticks; t++)
        {
            gameStateUpdateLogic();
            const auto now = sample();
            ASSERT_EQ(now.encounters, straight[t].encounters) << "encounter state differs at tick " << t;
            ASSERT_EQ(now.row, straight[t].row) << "finance row differs at tick " << t;
            ASSERT_EQ(now.park, straight[t].park) << "entities differ at tick " << t;
        }
    }
};

TEST_F(ZooEncounterSave, SaveMidSessionAndReloadMatches)
{
    const auto scene = buildScene(2);
    ASSERT_LT(until([&] { return phase(0) == EncounterPhase::inSession && record(0)->phaseTicks >= 100; }, kSessionLimitTicks),
              kSessionLimitTicks);
    // Over the end of this session and into the next: the second guest's walk up, its animal's walk and its payment.
    expectReloadMatches(kSessionTicks + 700);
    (void)scene;
}

TEST_F(ZooEncounterSave, SaveWhileTheAnimalIsWalkingAndReloadMatches)
{
    const auto scene = buildScene(1);
    ASSERT_LT(until([&] { return phase(0) == EncounterPhase::waitingForAnimal; }, kSessionLimitTicks), kSessionLimitTicks);
    tick(10); // on its way
    ASSERT_EQ(phase(0), EncounterPhase::waitingForAnimal);
    expectReloadMatches(kSessionTicks + 400);
    EXPECT_EQ(encountersRow(), kZebraPrice) << "paid once across the reload";
    (void)scene;
}

// Round 2 pair 3 (D-3657): "Hippo breakfast", a feed session of 40 at 3 a day, at a water exhibit. A hippo in the pool is
// swimming (settleLocomotion, any flooded tile), and the kiosk never serves a swimmer (IsEligibleServer, as for the
// capybara's meet): the dry hippo serves, and with none dry the kiosk shuts rather than breaks. Pinned here: neither an
// offer nor a session ever involves an animal in the water.
class ZooHippoEncounter : public ZooEncounterFlowFixture
{
protected:
    static constexpr std::string_view kHippoId = "zoo.animal.hippo";
    static constexpr money64 kHippoPrice = 40; // data/zoo/objects/zoo.animal.hippo: feed, £4
    static constexpr uint32_t kMoodSwingTicks = 10 * 546;
    static constexpr uint32_t kMinOpenPercent = 50; // measured: open about 90% of the time in the 3x3 pool pen

    void buildPoolPen()
    {
        buildPens({ { kPenWest, true, kHippoId, 2 } });
        const auto hippos = animalsOf(pens[0]);
        ASSERT_EQ(hippos.size(), 2u);
        hippoIds = { hippos[0]->id, hippos[1]->id };
        for (auto* hippo : hippos)
            hippo->welfare = Zoo::Animal::kMaxNeed;
        hippoSpecies = context->GetObjectManager().GetLoadedObjectEntryIndex(kHippoId);
    }

    Zoo::Animal& hippoAt(size_t index)
    {
        return *animalById(hippoIds[index]);
    }

    const AnimalSpecies& hippoData()
    {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(hippoSpecies)->getSpecies();
    }

    static bool InWater(const Zoo::Animal& animal)
    {
        return animal.anim == Zoo::AnimalAnimation::swim;
    }

    // Idle in `pose` until the timer, which is as long as it goes, runs out.
    static void rest(Zoo::Animal& animal, Zoo::AnimalAnimation pose)
    {
        animal.state = Zoo::AnimalState::idle;
        animal.subState = 0;
        animal.stateTimer = UINT16_MAX;
        animal.anim = pose;
        animal.frame = 0;
    }

    // In the middle of the pool, at rest in its swim pose, for as long as its idle timer lasts.
    void sink(Zoo::Animal& animal)
    {
        const TileCoordsXY pool{ pens[0].spec.west + 2, kPenTop + 2 };
        const auto centre = pool.toCoordsXY().toTileCentre();
        animal.moveTo({ centre.x, centre.y, animal.z });
        rest(animal, Zoo::AnimalAnimation::swim);
    }

    // Out on the dry east column, standing.
    void climbOut(Zoo::Animal& animal)
    {
        const TileCoordsXY bank{ pens[0].spec.west + 4, kPenTop + 2 };
        const auto centre = bank.toCoordsXY().toTileCentre();
        animal.moveTo({ centre.x, centre.y, animal.z });
        rest(animal, Zoo::AnimalAnimation::idle);
    }

    std::array<EntityId, 2> hippoIds{};
    ObjectEntryIndex hippoSpecies = kObjectEntryIndexNull;
};

TEST_F(ZooHippoEncounter, TheKioskSellsBreakfastForFortyWhileOneHippoSwimsAndTheOtherStandsOnTheBank)
{
    buildPoolPen();
    sink(hippoAt(0));
    climbOut(hippoAt(1));
    tick(1);
    ASSERT_TRUE(InWater(hippoAt(0)));
    ASSERT_FALSE(InWater(hippoAt(1)));
    EXPECT_EQ(PenOffer(pens[0].id), (KioskOffer{ hippoSpecies, EncounterKind::feed, kHippoPrice }));
    const std::vector<ServerCandidate> candidates{ ServerCandidateOf(hippoAt(0), hippoData()), ServerCandidateOf(hippoAt(1), hippoData()) };
    EXPECT_TRUE(candidates[0].isSwimming);
    EXPECT_EQ(PickServer(candidates), hippoIds[1].ToUnderlying()) << "the one on the bank serves, never the swimmer";
}

TEST_F(ZooHippoEncounter, TheKioskShutsWhileEveryHippoSwimsAndOpensAgainWhenOneClimbsOut)
{
    buildPoolPen();
    sink(hippoAt(0));
    sink(hippoAt(1));
    tick(1);
    EXPECT_FALSE(PenOffer(pens[0].id).has_value()) << "no hippo can be fed from the bank while all are in the water";
    climbOut(hippoAt(0));
    tick(1);
    EXPECT_EQ(PenOffer(pens[0].id), (KioskOffer{ hippoSpecies, EncounterKind::feed, kHippoPrice }));
}

TEST_F(ZooHippoEncounter, AGuestIsServedByTheHippoOnTheBankAndTheSwimmerStaysInThePool)
{
    buildPoolPen();
    sink(hippoAt(0));
    climbOut(hippoAt(1));
    const auto guests = queueGuests(0, 1);
    ASSERT_NE(hireKeeper(kKeeperStart), nullptr);
    const auto rowBefore = encountersRow();

    AnimalMotionTrace trace;
    std::optional<EntityId> serving;
    for (uint32_t t = 0; t < kSessionLimitTicks && zoo().encounters.totals.sold < 1; t++)
    {
        tick(1);
        if (!serving.has_value() && phase(0) == EncounterPhase::waitingForAnimal)
            serving = record(0)->animal;
        if (serving.has_value())
            trace.push_back(SampleOf(t, *animalById(*serving)));
        if (phase(0) == EncounterPhase::inSession)
        {
            ASSERT_TRUE(serving.has_value());
            EXPECT_FALSE(InWater(*animalById(*serving))) << "the hippo in session stands on the spot";
            EXPECT_EQ(animalById(*serving)->anim, AnimalAnimation::eat) << "a feed session plays eat";
        }
    }
    ASSERT_TRUE(serving.has_value()) << "no hippo was sent";
    EXPECT_EQ(*serving, hippoIds[1]) << "the dry hippo, not the swimmer";
    EXPECT_EQ(zoo().encounters.totals.sold, 1u);
    EXPECT_EQ(encountersRow() - rowBefore, kHippoPrice);
    EXPECT_EQ(guest(guests[0]).cashInPocket, kEncounterRichCash - kHippoPrice);
    EXPECT_TRUE(InWater(hippoAt(0))) << "the swimmer was never called out of the pool";
    EXPECT_EQ(hippoAt(0).encountersToday, 0);
    EXPECT_EQ(hippoAt(1).encountersToday, 1);
    EXPECT_EQ(FirstOf(MotionViolations(trace, { kMaxAnimalStepPerTick })), "") << "no teleports on the way to the spot";
}

// A hippo spends its day in the water, so the invariant a player would notice: left to themselves for ten days, the
// kiosk must be open for a good share of the time, not shut by the animals' own swimming.
TEST_F(ZooHippoEncounter, LeftAloneForTenDaysTheKioskIsOpenForAGoodShareOfTheTime)
{
    buildPoolPen();
    uint32_t open = 0;
    for (uint32_t t = 0; t < kMoodSwingTicks; t++)
    {
        for (auto id : hippoIds)
        {
            animalById(id)->welfare = Zoo::Animal::kMaxNeed;
            animalById(id)->fullness = animalById(id)->thirst = Zoo::Animal::kMaxNeed;
        }
        tick(1);
        open += PenOffer(pens[0].id).has_value() ? 1 : 0;
    }
    EXPECT_GE(open * 100 / kMoodSwingTicks, kMinOpenPercent) << "open " << open << " of " << kMoodSwingTicks << " ticks";
}
