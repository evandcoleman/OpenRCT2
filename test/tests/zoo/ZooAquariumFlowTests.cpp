/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 acceptance (D-3402..D-3417): an aquarium built, stocked and visited end to end. Each added tank raises the
// building's excitement and what a visit brings in; guests are hidden only inside, step no more than a tile a tick
// and come out at the exit, without growing bored at the longest visit. Neglect lowers welfare, excitement and the park
// rating; a species is refused from the wrong tank; a save taken mid-visit plays out as the unsaved game does.

#include "ZooAquariumFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumCare.h>
#include <openrct2/zoo/aquarium/AquariumGuests.h>
#include <openrct2/zoo/aquarium/AquariumRide.h>
#include <openrct2/zoo/aquarium/AquariumRules.h>
#include <openrct2/zoo/harness/AquariumTrace.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    constexpr std::string_view kMoonJelly = "zoo.animal.moon_jelly";
    constexpr std::string_view kOctopus = "zoo.animal.giant_pacific_octopus";
    constexpr std::string_view kShark = "zoo.animal.blacktip_reef_shark";
    constexpr uint32_t kVisitLimit = 10000;
    constexpr uint32_t kRatingsPassTicks = 64;
    // Guest::update lowers a rider's happiness once its time on the ride (in 128-tick steps) passes this.
    constexpr uint8_t kBoredTimeOnRide = 15;

    struct Stage
    {
        DisplayKind kind;
        std::string_view species;
        int16_t count;
    };

    // In rising appeal, so each stage adds a better tank and a new species.
    constexpr Stage kStages[] = {
        { DisplayKind::reef, kClownfish, 6 },
        { DisplayKind::jellyfish, kMoonJelly, 4 },
        { DisplayKind::octopusDen, kOctopus, 1 },
        { DisplayKind::sharkTunnel, kShark, 1 },
    };

    // A rider's visit, sampled every tick.
    struct RiderVisit
    {
        PeepTrace trace;
        money64 donation{};       // what left its pocket the tick the visit ended
        uint8_t maxTimeOnRide{};  // guestTimeOnRide, at its highest
        bool ended{};
    };
} // namespace

class ZooAquariumFlow : public ZooAquariumFixture
{
protected:
    // The building's tiles: a boarding guest vanishes from one of them.
    std::vector<TileCoordsXY> buildingTiles() const
    {
        std::vector<TileCoordsXY> tiles;
        for (int32_t x = kCentre.x - 1; x <= kCentre.x + 1; x++)
            for (int32_t y = kCentre.y - 1; y <= kCentre.y + 1; y++)
                tiles.push_back({ x, y });
        return tiles;
    }

    SpeciesLookup species()
    {
        auto& objects = context->GetObjectManager();
        return [&objects](ObjectEntryIndex index) { return objects.GetLoadedObject<AnimalObject>(index); };
    }

    int32_t excitementAfterAPass()
    {
        tick(kRatingsPassTicks);
        return GetRide(ride)->ratings.excitement;
    }

    int32_t ratingPoints()
    {
        return context->GetSimModules().attractionContribution(gameState()).ratingPoints;
    }

    uint8_t meanWelfare()
    {
        const auto traits = TankSpeciesFrom(species());
        uint32_t sum = 0;
        uint32_t tanks = 0;
        for (const auto& tank : record()->tanks)
        {
            if (const auto welfare = TankWelfare(tank, traits); welfare.has_value())
            {
                sum += *welfare;
                tanks++;
            }
        }
        return tanks == 0 ? 0 : static_cast<uint8_t>(sum / tanks);
    }

    void serviceTanks()
    {
        for (auto& tank : GetZooState(gameState()).aquariums.aquariums.front().tanks)
            tank = Serviced(tank);
    }

    EntityId sendRider()
    {
        ScriptedParkBuilder builder(gameState(), *context, ScriptedParkBuilder::Mode::attach);
        const auto result = builder.currentRide(ride).boardRiders(kPathFrom, 1).finish();
        EXPECT_TRUE(result.success) << result.error;
        return result.riders.empty() ? EntityId::GetNull() : result.riders.front();
    }

    // Ticks until the rider has left the ride (its onExitRide has run), sampling it every tick.
    RiderVisit followRider(EntityId rider)
    {
        RiderVisit visit;
        bool wasLeaving = false;
        for (uint32_t t = 0; t < kVisitLimit && !visit.ended; t++)
        {
            const auto* before = gameState().entities.getEntity<Guest>(rider);
            if (before == nullptr)
                break;
            const auto cash = before->cashInPocket;
            tick(1);
            const auto* guest = gameState().entities.getEntity<Guest>(rider);
            if (guest == nullptr)
                break;
            visit.trace.push_back(SamplePeep(gameState().currentTicks, *guest));
            visit.maxTimeOnRide = std::max(visit.maxTimeOnRide, guest->guestTimeOnRide);
            if (wasLeaving && guest->state != PeepState::leavingRide)
            {
                visit.ended = true;
                visit.donation = cash - guest->cashInPocket;
            }
            wasLeaving = guest->state == PeepState::leavingRide && guest->currentRide == ride;
        }
        return visit;
    }

    void expectCleanTrace(const RiderVisit& visit, uint32_t minHiddenTicks)
    {
        const auto jumps = TeleportsIn(visit.trace);
        EXPECT_TRUE(jumps.empty()) << jumps.front();
        const auto faults = GuestHiddenSpanFaults(visit.trace, ride, buildingTiles(), { kExit }, minHiddenTicks);
        EXPECT_TRUE(faults.empty()) << faults.front();
        EXPECT_TRUE(std::ranges::any_of(visit.trace, [](const PeepSample& s) { return !s.visible(); }))
            << "the rider was never inside";
        EXPECT_LE(visit.maxTimeOnRide, kBoredTimeOnRide) << "the visit bored the rider";
    }

    MemoryStream save()
    {
        MemoryStream ms;
        ParkFileExporter exporter;
        exporter.Export(gameState(), ms, kParkFileNetCompressionLevel);
        ms.SetPosition(0);
        return ms;
    }
};

TEST(ZooAquariumGuestTrace, CatchesTeleportsAndHidingOffTheRide)
{
    const auto ride = RideId::FromUnderlying(0);
    const CoordsXYZ building{ 8 * 32 + 16, 12 * 32 + 16, 112 };
    const CoordsXYZ exit{ 9 * 32 + 16, 11 * 32 + 16, 112 };
    const CoordsXYZ hidden{ kLocationNull, 0, 0 };
    const std::vector<TileCoordsXY> entries{ { 8, 12 } };
    const std::vector<TileCoordsXY> exits{ { 9, 11 } };

    const PeepTrace teleport{ { 1, building, PeepState::onRide, ride }, { 2, exit, PeepState::leavingRide, ride } };
    EXPECT_EQ(TeleportsIn(teleport).size(), 0u) << "one tile diagonally is a step";
    const PeepTrace jump{ { 1, building, PeepState::walking, ride }, { 2, { building.x + 96, building.y, 112 }, PeepState::walking, ride } };
    EXPECT_EQ(TeleportsIn(jump).size(), 1u);

    const PeepTrace offRide{ { 1, building, PeepState::walking, RideId::GetNull() },
                             { 2, hidden, PeepState::walking, RideId::GetNull() },
                             { 900, exit, PeepState::walking, RideId::GetNull() } };
    EXPECT_FALSE(GuestHiddenSpanFaults(offRide, ride, entries, exits, 384).empty());

    const PeepTrace offExit{ { 1, building, PeepState::onRide, ride },
                             { 2, hidden, PeepState::onRide, ride },
                             { 900, building, PeepState::leavingRide, ride } };
    EXPECT_FALSE(GuestHiddenSpanFaults(offExit, ride, entries, exits, 384).empty());

    const PeepTrace flicker{ { 1, building, PeepState::onRide, ride },
                             { 2, hidden, PeepState::onRide, ride },
                             { 3, exit, PeepState::leavingRide, ride } };
    EXPECT_FALSE(GuestHiddenSpanFaults(flicker, ride, entries, exits, 384).empty());

    const PeepTrace good{ { 1, building, PeepState::enteringRide, ride },
                          { 2, hidden, PeepState::onRide, ride },
                          { 900, exit, PeepState::leavingRide, ride } };
    EXPECT_TRUE(GuestHiddenSpanFaults(good, ride, entries, exits, 384).empty());
}

TEST_F(ZooAquariumFlow, BuildStockAndRunGuests)
{
    build();
    auto lastExcitement = excitementAfterAPass();
    money64 lastDonation = 0;
    for (const auto& stage : kStages)
    {
        SCOPED_TRACE(std::string(stage.species));
        const auto tank = static_cast<uint8_t>(record() == nullptr ? 0 : record()->tanks.size());
        ASSERT_EQ(addTank(stage.kind).error, GameActions::Status::ok);
        ASSERT_EQ(stock(tank, stage.species, stage.count).error, GameActions::Status::ok);
        // A keeper would: the stage's visit is judged on clean tanks.
        serviceTanks();

        const auto excitement = excitementAfterAPass();
        EXPECT_GT(excitement, lastExcitement) << "another tank should raise the excitement";
        lastExcitement = excitement;

        const auto rider = sendRider();
        ASSERT_FALSE(rider.IsNull());
        const auto visit = followRider(rider);
        ASSERT_TRUE(visit.ended) << "the rider never finished its visit";
        EXPECT_GT(visit.donation, lastDonation) << "another tank should bring in more";
        lastDonation = visit.donation;
        expectCleanTrace(visit, VisitTicks(static_cast<uint32_t>(record()->tanks.size()), DistinctSpecies(*record())));
    }
}

TEST_F(ZooAquariumFlow, TheLongestVisitDoesNotBoreTheRider)
{
    build();
    // Six tanks and four species: 384 + 128 x 6 + 96 x 4 = 1536, the cap.
    for (const auto& stage : kStages)
    {
        const auto tank = static_cast<uint8_t>(record() == nullptr ? 0 : record()->tanks.size());
        ASSERT_EQ(addTank(stage.kind).error, GameActions::Status::ok);
        ASSERT_EQ(stock(tank, stage.species, stage.count).error, GameActions::Status::ok);
    }
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(VisitTicks(6, DistinctSpecies(*record())), kMaxVisitTicks);

    const auto visit = followRider(sendRider());

    ASSERT_TRUE(visit.ended);
    expectCleanTrace(visit, kMaxVisitTicks);
}

TEST_F(ZooAquariumFlow, NeglectLowersWelfareAndRating)
{
    build();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(addTank(DisplayKind::jellyfish).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    ASSERT_EQ(stock(1, kMoonJelly, 4).error, GameActions::Status::ok);
    const auto excitement = excitementAfterAPass();
    const auto welfare = meanWelfare();
    const auto points = ratingPoints();

    // No keeper for 20 days.
    tickDays(20);

    EXPECT_LT(meanWelfare(), welfare);
    EXPECT_LT(excitementAfterAPass(), excitement);
    EXPECT_LT(ratingPoints(), points);
}

TEST_F(ZooAquariumFlow, WrongTankRefused)
{
    build();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    const auto cash = gameState().park.cash;

    const auto shark = stock(0, kShark, 1);
    const auto jelly = stock(0, kMoonJelly, 4);

    EXPECT_NE(shark.error, GameActions::Status::ok);
    EXPECT_EQ(std::get<StringId>(shark.errorMessage), StockRefusalMessage(StockRefusal::wrongKind));
    EXPECT_NE(jelly.error, GameActions::Status::ok);
    EXPECT_EQ(countIn(0, kShark), 0u);
    EXPECT_EQ(countIn(0, kMoonJelly), 0u);
    EXPECT_EQ(gameState().park.cash, cash) << "a refused stock costs nothing";
}

TEST_F(ZooAquariumFlow, SaveMidVisitReloadMatches)
{
    build();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    const auto rider = sendRider();
    ASSERT_FALSE(rider.IsNull());
    // Into the building.
    for (uint32_t t = 0; t < kVisitLimit; t++)
    {
        const auto* guest = gameState().entities.getEntity<Guest>(rider);
        ASSERT_NE(guest, nullptr);
        if (guest->state == PeepState::onRide && guest->x == kLocationNull)
            break;
        tick(1);
    }
    tick(100);
    const auto* inside = gameState().entities.getEntity<Guest>(rider);
    ASSERT_EQ(inside->state, PeepState::onRide);
    ASSERT_EQ(inside->x, kLocationNull);
    const auto savedRecord = *record();
    auto ms = save();

    const auto unsaved = followRider(rider);
    const auto unsavedRecord = *record();
    ASSERT_TRUE(unsaved.ended);

    ASSERT_TRUE(context->LoadParkFromStream(&ms, ""));
    ride = savedRecord.ride;
    ASSERT_NE(record(), nullptr);
    EXPECT_EQ(*record(), savedRecord);
    const auto* reloaded = gameState().entities.getEntity<Guest>(rider);
    ASSERT_NE(reloaded, nullptr);
    EXPECT_EQ(reloaded->state, PeepState::onRide) << "still inside after the load";
    EXPECT_EQ(reloaded->x, kLocationNull);
    const auto replayed = followRider(rider);

    ASSERT_TRUE(replayed.ended);
    EXPECT_EQ(replayed.trace.size(), unsaved.trace.size()) << "the visit ended on the same tick";
    EXPECT_EQ(replayed.donation, unsaved.donation);
    EXPECT_EQ(*record(), unsavedRecord);
    EXPECT_EQ(replayed.trace.back().position, unsaved.trace.back().position);
}
