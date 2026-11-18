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
#include <openrct2/zoo/guest/ViewCooldowns.h>
#include <openrct2/Context.h>
#include <limits>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionResult.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/peep/PeepActionFormat.h>
#include <openrct2/peep/GuestAttractionChoice.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/ride/ShopItem.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/guest/EnclosureAttractionProvider.h>
#include <openrct2/zoo/guest/EnclosureChoice.h>
#include <openrct2/zoo/guest/GuestFear.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // The fixture path runs along y = 3 (x 3..8); the enclosure (4..7, 4..7) lies across its +y edge.
    constexpr TileCoordsXY kViewTile{ 5, 3 };
    constexpr Direction kTowardEnclosure = 1;
    constexpr uint32_t kMaxTicksToStartViewing = 600;
    constexpr int32_t kMaxPeepStepPerTick = 2;
    // Capybara appeal (data/zoo/objects/zoo.animal.capybara).
    constexpr int32_t kCapybaraAppeal = 40;
    constexpr uint8_t kStartHappinessTarget = 100;

    // What the guest window (or, as a group, the guest list) says the guest is doing.
    std::string ActionText(const Guest& guest, bool asGroup = false)
    {
        Formatter ft;
        formatPeepActionTo(guest, ft, asGroup);
        return FormatStringIDLegacy(STR_STRINGID, ft.Data());
    }
} // namespace

class ZooGuestViewing : public ZooAnimalFixture
{
protected:
    EnclosureId home = EnclosureId::GetNull();
    EntityId animalId = EntityId::GetNull();
    EntityId guestId = EntityId::GetNull();

    void SetUp() override
    {
        ZooAnimalFixture::SetUp();
        context->GetSimModules().attractions().setViewAttemptChance(Sim::AttractionRegistry::kViewAttemptAlways);
    }

    // Fixture park with one sated capybara and a guest walking on the view tile.
    void buildViewingPark()
    {
        buildPark();
        home = encloseAround({ 5, 5 });
        ASSERT_FALSE(home.IsNull());
        auto* animal = spawnAnimal({ 5, 5 }, home);
        ASSERT_NE(animal, nullptr);
        animalId = animal->id;
        placeGuest(kViewTile);
    }

    void placeGuest(const TileCoordsXY& tile)
    {
        const auto location = tileCentre(tile);
        auto* guest = Guest::generate(location);
        ASSERT_NE(guest, nullptr);
        guest->outsideOfPark = false;
        ASSERT_EQ(guest->place(TileCoordsXYZ(location), true).error, GameActions::Status::ok);
        guest->happinessTarget = kStartHappinessTarget;
        guestId = guest->id;
    }

    Guest& guest()
    {
        return *gameState().entities.getEntity<Guest>(guestId);
    }

    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }

    bool isViewing()
    {
        return guest().state == PeepState::watching && (guest().currentSeat & kSeatFlagAttraction) != 0;
    }

    // Ticks until the guest views the enclosure; false if it never does.
    bool tickUntilViewing(uint32_t maxTicks = kMaxTicksToStartViewing)
    {
        for (uint32_t i = 0; i < maxTicks && !isViewing(); i++)
            tick(1);
        return isViewing();
    }

    // Ticks until the guest walks on from the walking state without ever viewing.
    bool viewsWithin(uint32_t ticks)
    {
        for (uint32_t i = 0; i < ticks; i++)
        {
            tick(1);
            if (isViewing())
                return true;
        }
        return false;
    }

    const Enclosure& homeEnclosure()
    {
        return *enclosure(home);
    }

    // Four guests watching across `edge` of the path at `pathTile`: every slot on that edge is taken.
    void fillViewSlots(const TileCoordsXYZ& pathTile, Direction edge)
    {
        for (uint8_t position = 0; position < 4; position++)
        {
            const auto location = tileCentre({ pathTile.x, pathTile.y });
            auto* watcher = Guest::generate(location);
            ASSERT_NE(watcher, nullptr);
            watcher->outsideOfPark = false;
            ASSERT_EQ(watcher->place(TileCoordsXYZ(location), true).error, GameActions::Status::ok);
            watcher->moveTo({ location.x, location.y, pathTile.toCoordsXYZ().z }); // on the path, not dropping onto it
            watcher->setState(PeepState::watching);
            watcher->currentSeat = kSeatFlagAttraction;
            watcher->var37 = static_cast<uint8_t>(edge | (position << 2));
            // Already standing, for as long as a watcher ever stands.
            watcher->subState = 1;
            watcher->timeToStand = 255;
        }
    }

    // Gives the guest a goal at the home pen's view edge on `tile`, chosen now, and returns it.
    Sim::AttractionGoal setGoalAt(const TileCoordsXY& tile)
    {
        const auto& edges = homeEnclosure().viewEdges;
        const auto it = std::find_if(edges.begin(), edges.end(), [&tile](const ViewEdge& edge) {
            return edge.pathTile.x == tile.x && edge.pathTile.y == tile.y && edge.edge == kTowardEnclosure;
        });
        EXPECT_NE(it, edges.end());
        const Sim::AttractionGoal goal{ { Sim::AttractionKind::enclosure, home.ToUnderlying() },
                                        it == edges.end() ? TileCoordsXYZ{} : it->pathTile,
                                        kTowardEnclosure,
                                        gameState().currentTicks };
        GetZooState(gameState()).attractionGoals.set(guestId, guest().peepId, goal);
        return goal;
    }
};

TEST_F(ZooGuestViewing, GuestAdjacentToEnclosureEntersWatching)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());

    EXPECT_TRUE(guest().currentRide.IsNull());
    EXPECT_EQ(guest().var37 & 3, kTowardEnclosure);
    const TileCoordsXYZ tile{ guest().nextLoc };
    EXPECT_EQ(tile.y, 3);
    EXPECT_GE(tile.x, 4);
    EXPECT_LE(tile.x, 7);
}

TEST_F(ZooGuestViewing, FinishingRaisesHappinessTargetBySatisfaction)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    clearDung(); // a dirty pen lowers satisfaction (D-1408): not what these tests measure
    animal().welfare = Animal::kMaxNeed; // needs decay may have run while the guest walked up
    guest().happinessTarget = kStartHappinessTarget;

    GuestFinishViewing(guest());

    // appeal * (welfare - 64) / 382 = 40 * 191 / 382 = 20.
    const int32_t expected = kCapybaraAppeal * (Animal::kMaxNeed - kWelfareNeutral) / kViewScale;
    EXPECT_EQ(expected, 20);
    EXPECT_EQ(guest().happinessTarget, kStartHappinessTarget + expected);
    EXPECT_EQ(guest().currentSeat & kSeatFlagAttraction, 0);
    EXPECT_EQ(homeEnclosure().stats.views, 1u);
    EXPECT_EQ(homeEnclosure().stats.satisfactionSum, expected);
}

// The view ends through Guest::updateWatching (the second hook), not only when called directly.
TEST_F(ZooGuestViewing, ViewEndsThroughUpdateWatchingAndRecordsView)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    for (int i = 0; i < 4000 && guest().state == PeepState::watching; i++)
        tick(1);

    EXPECT_EQ(guest().state, PeepState::walking);
    EXPECT_EQ(homeEnclosure().stats.views, 1u);
}

TEST_F(ZooGuestViewing, NoAnimalsNoViewing)
{
    buildPark();
    home = encloseAround({ 5, 5 });
    ASSERT_FALSE(home.IsNull());
    placeGuest(kViewTile);

    EXPECT_FALSE(viewsWithin(kMaxTicksToStartViewing));
}

TEST_F(ZooGuestViewing, OpaqueFenceBlocksViewing)
{
    auto result = ScriptedParkBuilder(gameState(), *context)
                      .map(16, 16)
                      .flatLand(14)
                      .ownAll()
                      .fenceRect(kEnclosureMin, kEnclosureMax, "rct2.scenery_wall.wfw1")
                      .pathLine({ 3, 3 }, { 8, 3 })
                      .finish();
    ASSERT_TRUE(result.success) << result.error;
    loadSpecies();
    home = encloseAround({ 5, 5 });
    ASSERT_FALSE(home.IsNull());
    ASSERT_NE(spawnAnimal({ 5, 5 }, home), nullptr);
    placeGuest(kViewTile);

    EXPECT_FALSE(viewsWithin(kMaxTicksToStartViewing));
}

TEST_F(ZooGuestViewing, LowWelfareGivesNonPositiveSatisfaction)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    clearDung(); // a dirty pen lowers satisfaction (D-1408): not what these tests measure
    animal().fullness = 0;
    animal().welfare = 0;
    guest().happinessTarget = kStartHappinessTarget;

    GuestFinishViewing(guest());

    // 40 * (0 - 64) / 382 truncates to -6.
    const int32_t expected = kCapybaraAppeal * (0 - kWelfareNeutral) / kViewScale;
    EXPECT_LE(expected, 0);
    EXPECT_EQ(guest().happinessTarget, kStartHappinessTarget + expected);
    EXPECT_EQ(homeEnclosure().stats.satisfactionSum, expected);
}

// M4 (D-1007): guests say what they made of the animals.
TEST_F(ZooGuestViewing, HappyAnimalsGiveAHappyThought)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    clearDung(); // a dirty pen lowers satisfaction (D-1408): not what these tests measure
    animal().welfare = 255;

    GuestFinishViewing(guest());

    EXPECT_EQ(guest().thoughts[0].type, PeepThoughtType::animalsHappy);
}

TEST_F(ZooGuestViewing, MiserableAnimalsGiveAnUnhappyThought)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    clearDung(); // a dirty pen lowers satisfaction (D-1408): not what these tests measure
    animal().welfare = kGuestSadWelfare - 1;

    GuestFinishViewing(guest());

    EXPECT_EQ(guest().thoughts[0].type, PeepThoughtType::animalsUnhappy);
}

TEST_F(ZooGuestViewing, MiddlingWelfareGivesNoThought)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    clearDung(); // a dirty pen lowers satisfaction (D-1408): not what these tests measure
    animal().welfare = kGuestSadWelfare;

    GuestFinishViewing(guest());

    for (const auto& thought : guest().thoughts)
    {
        EXPECT_NE(thought.type, PeepThoughtType::animalsHappy);
        EXPECT_NE(thought.type, PeepThoughtType::animalsUnhappy);
    }
}

// M4 (D-1006): an escaped animal frightens guests next to it, once per fright.
TEST_F(ZooGuestViewing, EscapedAnimalFrightensNearbyGuestOnce)
{
    buildViewingPark();
    auto result = ScriptedParkBuilder(gameState(), *context).removeFence({ 5, 4 }, 3).finish();
    ASSERT_TRUE(result.success) << result.error;
    tick(1);
    ASSERT_FALSE(animal().isHoused());
    animal().moveTo(tileCentre({ 5, 4 }));
    guest().moveTo(tileCentre(kViewTile));
    guest().happiness = 200;
    guest().happinessTarget = 200;

    gameState().currentTicks = animal().id.ToUnderlying() & kFearPeriodMask;
    ScareGuestsNearEscapedAnimals(gameState());

    EXPECT_EQ(guest().thoughts[0].type, PeepThoughtType::scaredByAnimal);
    EXPECT_EQ(guest().happiness, 200 - kFearHappinessPenalty);
    EXPECT_EQ(guest().happinessTarget, 200 - kFearHappinessPenalty);
    EXPECT_EQ(GetZooState(gameState()).guestsScared, 1u);

    ScareGuestsNearEscapedAnimals(gameState());
    EXPECT_EQ(GetZooState(gameState()).guestsScared, 1u) << "still frightened: not counted again";
}

TEST_F(ZooGuestViewing, FrightCounterSaturates)
{
    buildViewingPark();
    auto result = ScriptedParkBuilder(gameState(), *context).removeFence({ 5, 4 }, 3).finish();
    ASSERT_TRUE(result.success) << result.error;
    tick(1);
    ASSERT_FALSE(animal().isHoused());
    animal().moveTo(tileCentre({ 5, 4 }));
    guest().moveTo(tileCentre(kViewTile));
    GetZooState(gameState()).guestsScared = std::numeric_limits<uint32_t>::max();

    gameState().currentTicks = animal().id.ToUnderlying() & kFearPeriodMask;
    ScareGuestsNearEscapedAnimals(gameState());

    EXPECT_EQ(guest().thoughts[0].type, PeepThoughtType::scaredByAnimal);
    EXPECT_EQ(GetZooState(gameState()).guestsScared, std::numeric_limits<uint32_t>::max());
}

TEST_F(ZooGuestViewing, HousedAnimalsFrightenNobody)
{
    buildViewingPark();
    animal().moveTo(tileCentre({ 5, 4 }));
    gameState().currentTicks = animal().id.ToUnderlying() & kFearPeriodMask;

    ScareGuestsNearEscapedAnimals(gameState());

    EXPECT_EQ(GetZooState(gameState()).guestsScared, 0u);
}

TEST_F(ZooGuestViewing, EnclosureRemovedMidViewGivesNoEffect)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    clearDung(); // a dirty pen lowers satisfaction (D-1408): not what these tests measure
    animal().remove(gameState());
    guest().happinessTarget = kStartHappinessTarget;

    GuestFinishViewing(guest());

    EXPECT_EQ(guest().happinessTarget, kStartHappinessTarget);
    EXPECT_EQ(homeEnclosure().stats.views, 0u);
}

TEST_F(ZooGuestViewing, NoSceneryThoughtInserted)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    for (const auto& thought : guest().thoughts)
        EXPECT_NE(thought.type, PeepThoughtType::scenery);
}

// Parks with nothing to view must simulate exactly as upstream: the hook draws no random numbers.
TEST_F(ZooGuestViewing, NoRandomDrawWithoutAttractionInView)
{
    buildPark();
    placeGuest(kViewTile);
    tick(50); // land on the path and start walking
    const auto before = ScenarioRandState(); // copy

    EXPECT_FALSE(GuestTryViewAttraction(guest()));
    EXPECT_EQ(ScenarioRandState().s0, before.s0);
    EXPECT_EQ(ScenarioRandState().s1, before.s1);
}

// Per-tick trace walking -> viewing -> walking: the guest stays on its path tile while viewing,
// never jumps more than a walking step, never vanishes, and goes through no other state.
TEST_F(ZooGuestViewing, ViewingTraceIsContinuous)
{
    buildViewingPark();
    for (int i = 0; i < 200 && guest().state != PeepState::walking; i++)
        tick(1);
    ASSERT_EQ(guest().state, PeepState::walking);

    std::vector<PeepState> states{ guest().state };
    auto previous = guest().getLocation();
    bool viewed = false;
    for (int i = 0; i < 6000 && !(viewed && guest().state == PeepState::walking); i++)
    {
        tick(1);
        const auto position = guest().getLocation();
        ASSERT_NE(position.x, kLocationNull) << "tick " << i;
        ASSERT_LE(std::abs(position.x - previous.x), kMaxPeepStepPerTick) << "tick " << i;
        ASSERT_LE(std::abs(position.y - previous.y), kMaxPeepStepPerTick) << "tick " << i;
        if (isViewing())
        {
            viewed = true;
            ASSERT_EQ(TileCoordsXY(CoordsXY{ position.x, position.y }).y, 3) << "tick " << i;
        }
        if (guest().state != states.back())
            states.push_back(guest().state);
        previous = position;
    }

    const std::vector<PeepState> expected{ PeepState::walking, PeepState::watching, PeepState::walking };
    EXPECT_EQ(states, expected);
}

// Review: with no gate a guest pacing a fence re-viewed the same pen every few waypoints and
// stacked the happiness bonus. A completed view starts a per-guest, per-enclosure cooldown.
TEST_F(ZooGuestViewing, RepeatViewOfSameEnclosureWaitsForCooldown)
{
    constexpr uint32_t kMargin = 64;
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    for (int i = 0; i < 4000 && guest().state == PeepState::watching; i++)
        tick(1);
    ASSERT_EQ(guest().state, PeepState::walking);
    ASSERT_EQ(homeEnclosure().stats.views, 1u);

    // The guest keeps pacing the dead-end path along the fence, and every waypoint is a view chance.
    EXPECT_FALSE(viewsWithin(kRepeatViewCooldownTicks - kMargin));
    EXPECT_EQ(homeEnclosure().stats.views, 1u);
    EXPECT_TRUE(viewsWithin(kMargin + kMaxTicksToStartViewing));
}

// M6 (D-1505): a completed view goes into the guest's history for this visit.
TEST_F(ZooGuestViewing, ViewRecordsPenAndSpeciesInHistory)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    clearDung();
    animal().welfare = Animal::kMaxNeed;

    GuestFinishViewing(guest());

    const auto* record = GetZooState(gameState()).viewHistory.find(guestId, guest().peepId);
    ASSERT_NE(record, nullptr);
    EXPECT_TRUE(record->hasViewed(home));
    EXPECT_TRUE(record->hasSeen(capybara));
}

// The favourite follows GuestUpdateFavouriteRide: only a happy guest (happiness and target >= 160) adopts it,
// rated draw / 4 + satisfaction, and only when that beats the current favourite.
TEST_F(ZooGuestViewing, HappyViewerAdoptsTheSpeciesAsFavourite)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    clearDung();
    animal().welfare = Animal::kMaxNeed;
    guest().happiness = 200;
    guest().happinessTarget = 200;

    GuestFinishViewing(guest());

    const auto* record = GetZooState(gameState()).viewHistory.find(guestId, guest().peepId);
    ASSERT_NE(record, nullptr);
    constexpr int32_t kSatisfaction = 20;
    EXPECT_EQ(record->favouriteSpecies, capybara);
    EXPECT_EQ(record->favouriteRating, EnclosureDraw(kSatisfaction, false) / 4 + kSatisfaction);
}

TEST_F(ZooGuestViewing, UnhappyViewerAdoptsNoFavourite)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    clearDung();
    animal().welfare = Animal::kMaxNeed;
    guest().happiness = 100;
    guest().happinessTarget = 100;

    GuestFinishViewing(guest());

    const auto* record = GetZooState(gameState()).viewHistory.find(guestId, guest().peepId);
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->favouriteSpecies, kObjectEntryIndexNull);
    EXPECT_EQ(record->favouriteRating, 0);
}

namespace
{
    // A 32x8 park: a path along y = 3 from x = 2 to 20, with a loop north between x = 10 and 14
    // (so the junction at (10,3) offers two ways on), and a capybara pen (16..19, 4..7) south of it.
    constexpr TileCoordsXY kSeekerStart{ 4, 3 };
    constexpr TileCoordsXY kSeekerPenMin{ 16, 4 };
    constexpr TileCoordsXY kSeekerPenMax{ 19, 7 };
    constexpr TileCoordsXYZ kSeekerGoalTile{ 16, 3, 14 };
    constexpr Direction kSeekerGoalEdge = 1;
    constexpr uint32_t kMaxSeekTicks = 2000;

    struct SeekerFrame
    {
        uint32_t tick{};
        CoordsXYZ position;
        PeepState state{};
        bool hasHeading{};
        std::optional<Sim::AttractionGoal> goal;
    };
} // namespace

// M6 motion fixture (D-1504): a guest given an enclosure goal walks to the goal edge and views across it,
// with a per-tick trace: no teleports, never hidden, never a ride heading and a goal at once.
TEST_F(ZooGuestViewing, GoalSeekerReachesViewEdge)
{
    auto result = ScriptedParkBuilder(gameState(), *context)
                      .map(32, 12)
                      .flatLand(14)
                      .ownAll()
                      .pathLine({ 2, 3 }, { 20, 3 })
                      .pathLine({ 10, 1 }, { 10, 2 })
                      .pathLine({ 10, 1 }, { 14, 1 })
                      .pathLine({ 14, 1 }, { 14, 2 })
                      .fenceRect(kSeekerPenMin, kSeekerPenMax)
                      .finish();
    ASSERT_TRUE(result.success) << result.error;
    loadSpecies();
    // Chance views would let the guest stop on the way; this fixture is about the goal.
    context->GetSimModules().attractions().setViewAttemptChance(0);
    home = encloseAround({ 17, 5 });
    ASSERT_FALSE(home.IsNull());
    auto* resident = spawnAnimal({ 17, 5 }, home);
    ASSERT_NE(resident, nullptr);
    animalId = resident->id;
    placeGuest(kSeekerStart);
    guest().peepDirection = 2; // east, toward the junction
    guest().parkEntryTime = gameState().currentTicks;
    // 12 tiles is beyond the 10-tile sight square: only a guest with a map knows of the pen.
    guest().giveItem(ShopItem::map);

    // Hand the guest the pen through the seam, as GuestPickAttractionToGoOn would.
    auto& attractions = context->GetSimModules().attractions();
    const auto best = attractions.pickBest(gameState(), guest());
    ASSERT_TRUE(best.has_value());
    ASSERT_EQ(best->ref, (Sim::AttractionRef{ Sim::AttractionKind::enclosure, home.ToUnderlying() }));
    ASSERT_EQ(best->goalTile, kSeekerGoalTile);
    ASSERT_EQ(best->goalEdge, kSeekerGoalEdge);
    const auto pathDistance = best->goalTile.x - kSeekerStart.x;
    ASSERT_EQ(pathDistance, 12);
    best->provider->setGoal(gameState(), guest(), *best);
    ASSERT_TRUE(attractions.goalOf(gameState(), guest()).has_value());

    std::vector<SeekerFrame> trace;
    trace.push_back({ 0, guest().getLocation(), guest().state, !guest().guestHeadingToRideId.IsNull(),
                      attractions.goalOf(gameState(), guest()) });
    for (uint32_t t = 1; t <= kMaxSeekTicks && !isViewing(); t++)
    {
        tickWithoutDung(1);
        trace.push_back({ t, guest().getLocation(), guest().state, !guest().guestHeadingToRideId.IsNull(),
                          attractions.goalOf(gameState(), guest()) });
    }

    for (size_t i = 1; i < trace.size(); i++)
    {
        const auto& previous = trace[i - 1];
        const auto& frame = trace[i];
        ASSERT_NE(frame.position.x, kLocationNull) << "hidden at tick " << frame.tick;
        ASSERT_LE(std::abs(frame.position.x - previous.position.x), kMaxPeepStepPerTick) << "tick " << frame.tick;
        ASSERT_LE(std::abs(frame.position.y - previous.position.y), kMaxPeepStepPerTick) << "tick " << frame.tick;
        ASSERT_FALSE(frame.hasHeading && frame.goal.has_value()) << "ride heading and goal at tick " << frame.tick;
        const TileCoordsXY tile{ CoordsXY{ frame.position.x, frame.position.y } };
        ASSERT_EQ(tile.y == 1 || (tile.x == 10 && tile.y == 2), false) << "took the long way at tick " << frame.tick;
    }
    ASSERT_TRUE(isViewing()) << "never viewed within " << kMaxSeekTicks << " ticks";
    EXPECT_EQ(TileCoordsXYZ{ guest().nextLoc }, kSeekerGoalTile);
    EXPECT_EQ(guest().var37 & 3, kSeekerGoalEdge);
    EXPECT_FALSE(trace.back().goal.has_value()) << "the goal ends on arrival";
    // Every frame before arrival still held the goal: it was not dropped and re-found on the way.
    for (size_t i = 0; i + 1 < trace.size(); i++)
        EXPECT_TRUE(trace[i].goal.has_value()) << "goal lost at tick " << trace[i].tick;
    EXPECT_EQ(homeEnclosure().stats.goalsChosen, 1u);
    EXPECT_EQ(homeEnclosure().stats.goalArrivals, 1u);
}

TEST_F(ZooGuestViewing, GoalTimesOutAfterItsWindow)
{
    buildViewingPark();
    auto& attractions = context->GetSimModules().attractions();
    const auto best = attractions.pickBest(gameState(), guest());
    ASSERT_TRUE(best.has_value());
    best->provider->setGoal(gameState(), guest(), *best);
    // Chosen just over the window ago: the guest gives up at its next waypoint instead of arriving.
    auto& goals = GetZooState(gameState()).attractionGoals;
    auto stale = *goals.find(guestId, guest().peepId);
    stale.chosenTick = gameState().currentTicks - Sim::kAttractionGoalTimeoutTicks - 1;
    goals.set(guestId, guest().peepId, stale);

    for (uint32_t i = 0; i < kMaxTicksToStartViewing && GuestHasAttractionGoal(guest()); i++)
        tickWithoutDung(1);

    EXPECT_FALSE(GuestHasAttractionGoal(guest()));
    EXPECT_EQ(homeEnclosure().stats.goalsChosen, 1u);
    EXPECT_EQ(homeEnclosure().stats.goalArrivals, 0u);
}

// D-1504 (amended): a crowded goal edge sends the guest on to the pen's nearest spot with room, keeping the goal's
// choice time, so the timeout still bounds it.
TEST_F(ZooGuestViewing, AFullGoalEdgeMovesTheGoalToTheNearestFreeSpot)
{
    buildViewingPark();
    const auto chosen = setGoalAt(kViewTile);
    fillViewSlots(chosen.tile, kTowardEnclosure);
    const auto& goals = GetZooState(gameState()).attractionGoals;

    // Until the guest's first waypoint on the goal tile has been dealt with.
    for (uint32_t i = 0; i < kMaxTicksToStartViewing && goals.find(guestId, guest().peepId) == chosen; i++)
        tickWithoutDung(1);

    const auto moved = goals.find(guestId, guest().peepId);
    ASSERT_TRUE(moved.has_value());
    EXPECT_EQ(moved->ref, chosen.ref);
    EXPECT_EQ(moved->chosenTick, chosen.chosenTick);
    EXPECT_EQ(moved->edge, kTowardEnclosure);
    EXPECT_EQ(moved->tile.y, kViewTile.y);
    EXPECT_EQ(std::abs(moved->tile.x - kViewTile.x), 1);
    EXPECT_FALSE(isViewing());
}

// Upstream guests carry on along a plain stretch of path rather than turn back; one whose goal lies behind it turns
// round instead of walking to the dead end first (D-1504).
TEST_F(ZooGuestViewing, AGoalBehindTurnsTheGuestBack)
{
    buildPark();
    home = encloseAround({ 5, 5 });
    ASSERT_FALSE(home.IsNull());
    ASSERT_NE(spawnAnimal({ 5, 5 }, home), nullptr);
    constexpr TileCoordsXY kStart{ 7, 3 };
    placeGuest(kStart);
    for (uint32_t i = 0; i < kMaxTicksToStartViewing && guest().state != PeepState::walking; i++)
        tickWithoutDung(1);
    ASSERT_EQ(guest().state, PeepState::walking);
    constexpr Direction kEast = 2; // towards the dead end at x 8
    guest().peepDirection = kEast;
    guest().setDestination(guest().getLocation()); // decides its next tile on the next tick
    setGoalAt({ 4, 3 });

    int32_t furthestEast = kStart.x;
    for (uint32_t i = 0; i < kMaxTicksToStartViewing && !isViewing(); i++)
    {
        tickWithoutDung(1);
        furthestEast = std::max<int32_t>(furthestEast, TileCoordsXY{ CoordsXY{ guest().x, guest().y } }.x);
    }

    EXPECT_TRUE(isViewing());
    EXPECT_EQ(furthestEast, kStart.x);
}

TEST_F(ZooGuestViewing, NoFreeSpotAnywhereEndsTheGoal)
{
    buildViewingPark();
    setGoalAt(kViewTile);
    for (const auto& edge : homeEnclosure().viewEdges)
        fillViewSlots(edge.pathTile, edge.edge);

    for (uint32_t i = 0; i < kMaxTicksToStartViewing && GuestHasAttractionGoal(guest()); i++)
        tickWithoutDung(1);

    EXPECT_FALSE(GuestHasAttractionGoal(guest()));
    EXPECT_FALSE(isViewing());
    EXPECT_EQ(homeEnclosure().stats.goalArrivals, 0u);
}

TEST_F(ZooGuestViewing, LeavingTheParkEndsTheGoal)
{
    buildViewingPark();
    auto& attractions = context->GetSimModules().attractions();
    const auto best = attractions.pickBest(gameState(), guest());
    ASSERT_TRUE(best.has_value());
    best->provider->setGoal(gameState(), guest(), *best);
    ASSERT_TRUE(GuestHasAttractionGoal(guest()));

    GuestEndAttractionGoal(guest(), Sim::GoalEnd::left);

    EXPECT_FALSE(GuestHasAttractionGoal(guest()));
}

TEST_F(ZooGuestViewing, PickingAgainWithAGoalChangesNothing)
{
    buildViewingPark();
    auto& attractions = context->GetSimModules().attractions();
    const auto best = attractions.pickBest(gameState(), guest());
    ASSERT_TRUE(best.has_value());
    best->provider->setGoal(gameState(), guest(), *best);

    // With a goal, picking again changes nothing (upstream's early return for a heading, generalised).
    GuestPickAttractionToGoOn(guest());
    EXPECT_TRUE(guest().guestHeadingToRideId.IsNull());
    EXPECT_TRUE(GuestHasAttractionGoal(guest()));
}

namespace
{
    // A 24x10 park: the guest's path along y = 3 runs x 2..8; a second path, joined to nothing, runs x 12..18 with a
    // capybara pen (13..16, 4..7) south of it. The pen can be seen on the map but never reached.
    constexpr TileCoordsXY kStrandedStart{ 4, 3 };
    constexpr TileCoordsXY kFarPenMin{ 13, 4 };
    constexpr TileCoordsXY kFarPenMax{ 16, 7 };
    // Upstream's time-based leave check: due 5 x 2048 ticks after entry, run once every 512 ticks
    // (Guest::tick128UpdateGuest's 0x1FF mask).
    constexpr uint32_t kLeaveDueTicks = 5 * 2048;
    constexpr uint32_t kLeaveCheckTicks = 512;
} // namespace

// P1 (D-1512): with no rides, a pen the guest can never reach must not hold it in the park. It gives the pen up once
// its goal times out or ends unreachable, and leaves at the next time-based check.
TEST_F(ZooGuestViewing, AnUnreachablePenDoesNotKeepTheGuestInThePark)
{
    auto result = ScriptedParkBuilder(gameState(), *context)
                      .map(24, 10)
                      .flatLand(14)
                      .ownAll()
                      .pathLine({ 2, 3 }, { 8, 3 })
                      .pathLine({ 12, 3 }, { 18, 3 })
                      .fenceRect(kFarPenMin, kFarPenMax)
                      .finish();
    ASSERT_TRUE(result.success) << result.error;
    loadSpecies();
    context->GetSimModules().attractions().setViewAttemptChance(0);
    home = encloseAround({ 14, 5 });
    ASSERT_FALSE(home.IsNull());
    ASSERT_NE(spawnAnimal({ 14, 5 }, home), nullptr);
    placeGuest(kStrandedStart);
    guest().giveItem(ShopItem::map);
    ASSERT_TRUE(context->GetSimModules().attractions().pickBest(gameState(), guest()).has_value());
    for (uint32_t i = 0; i < kMaxTicksToStartViewing && guest().state != PeepState::walking; i++)
        tickWithoutDung(1);
    ASSERT_EQ(guest().state, PeepState::walking);
    // Due to leave now.
    guest().parkEntryTime = gameState().currentTicks - kLeaveDueTicks;

    // Upstream leaves at the first check. Here the first check hands out the pen, the goal runs out its window,
    // and the check after that finds nothing left to offer.
    const uint32_t bound = kLeaveCheckTicks + Sim::kAttractionGoalTimeoutTicks + kLeaveCheckTicks;
    uint32_t ticks = 0;
    while (ticks < bound && !guest().peepFlags.has(PeepFlag::leavingPark))
    {
        tickWithoutDung(1);
        ticks++;
    }

    EXPECT_TRUE(guest().peepFlags.has(PeepFlag::leavingPark)) << "still in the park after " << ticks << " ticks";
    EXPECT_EQ(homeEnclosure().stats.goalsChosen, 1u) << "the pen is offered once";
    EXPECT_EQ(homeEnclosure().stats.goalArrivals, 0u);
}

// A guest whose viewed list is full has seen all it will remember: it is offered nothing more, as if satisfied.
TEST_F(ZooGuestViewing, AFullViewedListOffersNoMorePens)
{
    buildViewingPark();
    auto& record = GetZooState(gameState()).viewHistory.recordFor(guestId, guest().peepId);
    for (uint16_t id = 1000; record.viewedPens.size() < kMaxViewedPensPerGuest; id++)
        record.addViewedPen(EnclosureId::FromUnderlying(id));
    ASSERT_FALSE(record.hasViewed(home));

    EXPECT_FALSE(context->GetSimModules().attractions().pickBest(gameState(), guest()).has_value());
}

// Likewise once the gave-up list is full: a further pen given up on could not be remembered.
TEST_F(ZooGuestViewing, AFullGaveUpListOffersNoMorePens)
{
    buildViewingPark();
    auto& record = GetZooState(gameState()).viewHistory.recordFor(guestId, guest().peepId);
    for (uint16_t id = 1000; record.gaveUpPens.size() < kMaxGaveUpPensPerGuest; id++)
        record.addGaveUpPen(EnclosureId::FromUnderlying(id));
    ASSERT_FALSE(record.hasGivenUp(home));

    EXPECT_FALSE(context->GetSimModules().attractions().pickBest(gameState(), guest()).has_value());
}

namespace
{
    struct GaveUpCase
    {
        Sim::GoalEnd reason;
        bool offeredAgain;
    };
} // namespace

// A goal that ends unreachable, timed out or invalid gives the pen up for that guest; a superseded one does not.
TEST_F(ZooGuestViewing, APenGivenUpOnIsNotOfferedAgain)
{
    const std::vector<GaveUpCase> cases{ { Sim::GoalEnd::unreachable, false },
                                         { Sim::GoalEnd::timedOut, false },
                                         { Sim::GoalEnd::invalid, false },
                                         { Sim::GoalEnd::superseded, true } };
    for (const auto& c : cases)
    {
        buildViewingPark();
        auto& attractions = context->GetSimModules().attractions();
        const auto best = attractions.pickBest(gameState(), guest());
        ASSERT_TRUE(best.has_value());
        best->provider->setGoal(gameState(), guest(), *best);

        attractions.clearGoal(gameState(), guest(), c.reason);

        EXPECT_EQ(attractions.pickBest(gameState(), guest()).has_value(), c.offeredAgain)
            << "reason " << static_cast<int>(c.reason);
    }
}

// M17 (D-2704): a guest at a pen says what it is watching, not "Looking at scenery".
TEST_F(ZooGuestViewing, GuestAtAPenSaysWhichAnimalsItWatches)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());

    EXPECT_EQ(ActionText(guest()), "Watching the capybaras");
    EXPECT_EQ(ActionText(guest(), true), "Guests watching the capybaras");
}

TEST_F(ZooGuestViewing, MixedPenNamesTheSpeciesThatClearlyLeads)
{
    buildViewingPark();
    const auto flamingo = loadSpeciesObject("zoo.animal.flamingo");
    ASSERT_NE(flamingo, kObjectEntryIndexNull);
    ASSERT_NE(spawnAnimal({ 6, 6 }, home, flamingo), nullptr);
    ASSERT_TRUE(tickUntilViewing());

    // One capybara, one flamingo: no species leads.
    EXPECT_EQ(ActionText(guest()), "Watching the animals");
    ASSERT_NE(spawnAnimal({ 6, 5 }, home, flamingo), nullptr);
    EXPECT_EQ(ActionText(guest()), "Watching the flamingos");
}

TEST_F(ZooGuestViewing, WatchingWithoutAnAttractionStillLooksAtScenery)
{
    buildViewingPark();
    guest().setState(PeepState::watching);
    guest().currentSeat = 0;

    EXPECT_EQ(ActionText(guest()), "Looking at scenery");
}

TEST_F(ZooGuestViewing, ThoughtsNameTheSpeciesWatched)
{
    buildViewingPark();
    ASSERT_TRUE(tickUntilViewing());
    clearDung();
    animal().welfare = 255;

    GuestFinishViewing(guest());

    ASSERT_EQ(guest().thoughts[0].type, PeepThoughtType::animalsHappy);
    Formatter ft;
    PeepThoughtSetFormatArgs(&guest().thoughts[0], ft);
    EXPECT_EQ(FormatStringIDLegacy(STR_STRINGID, ft.Data()), "The capybaras here look happy");
}
