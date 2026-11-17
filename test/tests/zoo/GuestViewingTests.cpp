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
#include <openrct2/peep/GuestViewing.h>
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
