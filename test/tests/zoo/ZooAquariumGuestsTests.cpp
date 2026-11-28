/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 (D-3410..D-3413): a guest inside an aquarium says which tank it is watching, walking past each in turn. Leaving,
// it takes the visit's satisfaction, remembers the species, thinks about them and, having paid nothing, donates. A paid
// aquarium sells tickets as any ride; a park without money takes nothing. The excitement rating and the park rating
// follow the tanks.

#include "ZooAquariumFixture.h"

#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Finance.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/peep/PeepActionFormat.h>
#include <openrct2/ride/RideRatings.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumCare.h>
#include <openrct2/zoo/aquarium/AquariumGuests.h>
#include <openrct2/zoo/aquarium/AquariumRide.h>
#include <openrct2/zoo/aquarium/AquariumRules.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <set>
#include <string>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    constexpr std::string_view kMoonJelly = "zoo.animal.moon_jelly";
    constexpr uint32_t kVisitLimit = 8000;
    // Ratings go round the rides one at a time; with one ride a pass takes a handful of ticks.
    constexpr uint32_t kRatingsPassTicks = 64;

    std::string ActionText(const Guest& guest)
    {
        Formatter ft;
        formatPeepActionTo(guest, ft, false);
        return FormatStringIDLegacy(STR_STRINGID, ft.Data());
    }
} // namespace

class ZooAquariumGuests : public ZooAquariumFixture
{
protected:
    EntityId guestId{ EntityId::GetNull() };

    // The free aquarium with one guest heading for it.
    void buildWithGuest()
    {
        const auto result = buildAquarium(0, 1);
        ASSERT_TRUE(result.success) << result.error;
        ASSERT_NE(aquarium(result), nullptr);
        ASSERT_EQ(result.riders.size(), 1u);
        ride = aquarium(result)->id;
        guestId = result.riders.front();
        gameState().park.cash = kTestCash;
    }

    Guest* guest()
    {
        return gameState().entities.getEntity<Guest>(guestId);
    }

    bool isInside()
    {
        const auto* g = guest();
        return g != nullptr && g->state == PeepState::onRide && g->currentRide == ride;
    }

    SpeciesLookup species()
    {
        auto& objects = context->GetObjectManager();
        return [&objects](ObjectEntryIndex index) { return objects.GetLoadedObject<AnimalObject>(index); };
    }

    uint32_t visits()
    {
        const auto* found = record();
        return found == nullptr ? 0 : found->totals.visits;
    }

    // What the guest said each tick it was inside, until the visit ended.
    std::set<std::string> watchVisit()
    {
        std::set<std::string> said;
        for (uint32_t t = 0; t < kVisitLimit && visits() == 0; t++)
        {
            tick(1);
            if (isInside())
                said.insert(ActionText(*guest()));
        }
        return said;
    }

    // The guest's state the tick before its visit ended, and what the visit was worth then.
    struct VisitEnd
    {
        money64 cashBefore{};
        money64 cashAfter{};
        int32_t expectedSatisfaction{};
        bool ended{};
    };

    VisitEnd runVisit()
    {
        VisitEnd end;
        for (uint32_t t = 0; t < kVisitLimit && !end.ended; t++)
        {
            const auto* found = record();
            end.expectedSatisfaction = found == nullptr ? 0 : VisitOutcome(*found, species()).satisfaction;
            end.cashBefore = guest() == nullptr ? 0 : guest()->cashInPocket;
            tick(1);
            end.ended = visits() > 0;
            end.cashAfter = guest() == nullptr ? 0 : guest()->cashInPocket;
        }
        return end;
    }

    bool hasThought(PeepThoughtType type, ObjectEntryIndex item)
    {
        const auto* g = guest();
        return g != nullptr && std::ranges::any_of(g->thoughts, [type, item](const PeepThought& t) {
                   return t.type == type && t.item == item;
               });
    }

    int32_t ratingPoints()
    {
        return context->GetSimModules().attractionContribution(gameState()).ratingPoints;
    }
};

TEST(ZooAquariumWatchedTank, AVisitWalksPastEveryStockedTankInTurn)
{
    constexpr uint16_t kTicks = 1000;
    std::set<size_t> seen;
    size_t last = 0;
    for (uint32_t t = 0; t < kTicks; t++)
    {
        const auto tank = WatchedTank(3, t, 0, kTicks);
        ASSERT_TRUE(tank.has_value());
        EXPECT_GE(*tank, last) << "the walk goes one way";
        last = *tank;
        seen.insert(*tank);
    }
    EXPECT_EQ(seen, (std::set<size_t>{ 0, 1, 2 }));
    EXPECT_FALSE(WatchedTank(0, 10, 0, kTicks).has_value());
    EXPECT_NE(WatchedTank(3, 0, 0, kTicks), WatchedTank(3, 0, 4, kTicks)) << "seats start at different tanks";
}

TEST_F(ZooAquariumGuests, AJellyOnlyAquariumReadsWatchingTheJellyfish)
{
    buildWithGuest();
    ASSERT_EQ(addTank(DisplayKind::jellyfish).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kMoonJelly, 4).error, GameActions::Status::ok);

    const auto said = watchVisit();

    EXPECT_EQ(said, (std::set<std::string>{ "Watching the jellyfish" }));
}

TEST_F(ZooAquariumGuests, AMixedAquariumWalksTheGuestPastEachTank)
{
    buildWithGuest();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(addTank(DisplayKind::jellyfish).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    ASSERT_EQ(stock(1, kMoonJelly, 4).error, GameActions::Status::ok);

    const auto said = watchVisit();

    EXPECT_EQ(said, (std::set<std::string>{ "Watching the clownfish", "Watching the jellyfish" }));
}

TEST_F(ZooAquariumGuests, LeavingAFreeAquariumTheGuestThinksRemembersAndDonates)
{
    buildWithGuest();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    const auto clownfish = loadedIndex(kClownfish);

    const auto end = runVisit();

    ASSERT_TRUE(end.ended) << "the guest never finished a visit";
    ASSERT_GT(end.expectedSatisfaction, 0);
    const auto donation = std::min<money64>(end.cashBefore, end.expectedSatisfaction * kDonationPerSatisfactionPoint);
    EXPECT_EQ(end.cashBefore - end.cashAfter, donation);
    EXPECT_EQ(record()->totals.donations, donation);
    EXPECT_EQ(record()->totals.visits, 1u);
    EXPECT_TRUE(hasThought(PeepThoughtType::animalsHappy, clownfish));
    auto& history = GetZooState(gameState()).viewHistory.recordFor(guestId, guest()->peepId);
    EXPECT_TRUE(history.hasSeen(clownfish));
}

TEST_F(ZooAquariumGuests, APaidAquariumSellsATicketAndTakesNoDonation)
{
    buildWithGuest();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    gameState().park.flags.set(ParkFlag::unlockAllPrices);
    constexpr money64 kTicket = 1.00_GBP;
    GetRide(ride)->price[0] = kTicket;
    const auto ticketsBefore = gameState().park.expenditureTable[0][EnumValue(ExpenditureType::parkRideTickets)];

    const auto end = runVisit();

    ASSERT_TRUE(end.ended);
    EXPECT_EQ(gameState().park.expenditureTable[0][EnumValue(ExpenditureType::parkRideTickets)], ticketsBefore + kTicket);
    EXPECT_EQ(end.cashBefore, end.cashAfter) << "a guest who paid gives nothing on the way out";
    EXPECT_EQ(record()->totals.donations, 0);
    EXPECT_EQ(record()->totals.visits, 1u);
}

TEST_F(ZooAquariumGuests, AParkWithoutMoneyTakesNothing)
{
    buildWithGuest();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    gameState().park.flags.set(ParkFlag::noMoney);

    const auto end = runVisit();

    ASSERT_TRUE(end.ended);
    EXPECT_EQ(end.cashBefore, end.cashAfter);
    EXPECT_EQ(record()->totals.donations, 0);
    EXPECT_TRUE(hasThought(PeepThoughtType::animalsHappy, loadedIndex(kClownfish))) << "the view still pleases";
}

TEST_F(ZooAquariumGuests, ADirtyTankMakesGuestsUnhappyAboutItsAnimals)
{
    build();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    auto& tank = GetZooState(gameState()).aquariums.aquariums.front().tanks.front();
    const auto clean = VisitOutcome(*record(), species());
    EXPECT_EQ(clean.unhappySubject, kObjectEntryIndexNull);
    EXPECT_EQ(clean.happySubject, loadedIndex(kClownfish));
    EXPECT_EQ(clean.seen, (std::vector<ObjectEntryIndex>{ loadedIndex(kClownfish) }));

    tank.water = 20;
    tank.food = 0;
    const auto dirty = VisitOutcome(*record(), species());

    EXPECT_EQ(dirty.unhappySubject, loadedIndex(kClownfish));
    EXPECT_LT(dirty.satisfaction, clean.satisfaction);
}

// M24c (D-3450): the m24 tour's neglect leg caught a guest thinking both "The clownfish here look miserable" and "The
// clownfish here look happy". A sad tank's animals are never also the happy thought.
TEST_F(ZooAquariumGuests, ANeglectedTankIsNeverAlsoTheHappyThought)
{
    build();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(addTank(DisplayKind::jellyfish).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    ASSERT_EQ(stock(1, kMoonJelly, 4).error, GameActions::Status::ok);
    auto& tanks = GetZooState(gameState()).aquariums.aquariums.front().tanks;

    for (auto& tank : tanks)
    {
        tank.water = 20;
        tank.food = 0;
    }
    const auto allSad = VisitOutcome(*record(), species());
    ASSERT_GT(allSad.satisfaction, 0) << "two species still please a little";
    EXPECT_NE(allSad.unhappySubject, kObjectEntryIndexNull);
    EXPECT_EQ(allSad.happySubject, kObjectEntryIndexNull) << "no tank is fit to be happy about";

    tanks[1] = Serviced(tanks[1]);
    const auto oneSad = VisitOutcome(*record(), species());
    EXPECT_EQ(oneSad.unhappySubject, loadedIndex(kClownfish));
    EXPECT_EQ(oneSad.happySubject, loadedIndex(kMoonJelly)) << "the healthy tank is the happy one";
}

TEST_F(ZooAquariumGuests, ExcitementFollowsTheTanksAndTheirWelfare)
{
    build();
    tick(kRatingsPassTicks);
    EXPECT_EQ(GetRide(ride)->ratings.excitement, Excitement(0, 0, false, kNeutralTankWelfare)) << "an empty aquarium rates as its base";

    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    tick(kRatingsPassTicks);
    const auto& tank = record()->tanks.front();
    auto& objects = context->GetObjectManager();
    const auto welfare = TankWelfare(
        tank, TankSpeciesFrom([&objects](ObjectEntryIndex i) { return objects.GetLoadedObject<AnimalObject>(i); }));
    ASSERT_TRUE(welfare.has_value());
    const auto stocked = Excitement(1, 1, false, *welfare);
    EXPECT_EQ(GetRide(ride)->ratings.excitement, stocked);
    EXPECT_GT(stocked, Excitement(0, 0, false, kNeutralTankWelfare));
    EXPECT_EQ(GetRide(ride)->ratings.intensity, kAquariumIntensity);
    EXPECT_EQ(GetRide(ride)->ratings.nausea, kAquariumNausea);
}

TEST_F(ZooAquariumGuests, NeglectedTanksLowerTheParkRating)
{
    build();
    const auto empty = ratingPoints();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    const auto healthy = ratingPoints();
    EXPECT_GT(healthy, empty) << "a healthy tank adds to the park rating";

    auto& tank = GetZooState(gameState()).aquariums.aquariums.front().tanks.front();
    tank.water = 20;
    tank.food = 0;
    EXPECT_LT(ratingPoints(), healthy);
}
