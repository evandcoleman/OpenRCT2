/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 (D-3404, D-3406, D-3417): tanks are bought and stocked through game actions on the aquarium; the rules refuse a
// bad stocking, and demolishing the building drops its tanks so a reused ride id starts empty.

#include "ZooAquariumFixture.h"

#include <array>
#include <gtest/gtest.h>
#include <openrct2/Game.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/RideDemolishAction.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Finance.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AquariumStockAction.h>
#include <openrct2/zoo/actions/AquariumTankAddAction.h>
#include <openrct2/zoo/actions/AquariumTankRemoveAction.h>
#include <openrct2/zoo/aquarium/AquariumRules.h>
#include <openrct2/zoo/aquarium/AquariumState.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    constexpr std::string_view kMoonJelly = "zoo.animal.moon_jelly";
    constexpr std::string_view kShark = "zoo.animal.blacktip_reef_shark";
    constexpr std::string_view kOctopus = "zoo.animal.giant_pacific_octopus";
    constexpr std::string_view kCapybara = "zoo.animal.capybara";
    constexpr money64 kClownfishPrice = 400; // £40, zoo.animal.clownfish
    constexpr money64 kTestCash = 1'000'000; // £100,000: six shark tunnels and their sharks

    StringId MessageOf(const GameActions::Result& result)
    {
        return std::get<StringId>(result.errorMessage);
    }
} // namespace

class ZooAquariumActions : public ZooAquariumFixture
{
protected:
    RideId ride{ RideId::GetNull() };

    void build(std::span<const std::string_view> uninventedSpecies = {})
    {
        const auto result = buildAquarium(0, 0, uninventedSpecies);
        ASSERT_TRUE(result.success) << result.error;
        ASSERT_NE(aquarium(result), nullptr);
        ride = aquarium(result)->id;
        gameState().park.cash = kTestCash;
    }

    // Runs now, as the builder does, rather than queueing the action for the next tick.
    GameActions::Result run(const GameActions::GameAction& action)
    {
        const bool wasInUpdateCode = gInUpdateCode;
        gInUpdateCode = true;
        auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = wasInUpdateCode;
        return result;
    }

    GameActions::Result addTank(TankKind kind)
    {
        return run(AquariumTankAddAction(ride, kind));
    }

    GameActions::Result stock(uint8_t tank, std::string_view species, int16_t delta)
    {
        return run(AquariumStockAction(ride, tank, loadedIndex(species), delta));
    }

    const AquariumRecord* record()
    {
        return GetZooState(gameState()).aquariums.find(ride);
    }

    uint16_t countIn(uint8_t tank, std::string_view species)
    {
        const auto* found = record();
        return found == nullptr || tank >= found->tanks.size() ? 0 : CountOf(found->tanks[tank], loadedIndex(species));
    }
};

TEST_F(ZooAquariumActions, AddingATankChargesItsCostToConstruction)
{
    build();
    ASSERT_EQ(record(), nullptr) << "a new aquarium has no tanks";
    const auto cashBefore = gameState().park.cash;

    const auto result = addTank(TankKind::reef);

    ASSERT_EQ(result.error, GameActions::Status::ok);
    EXPECT_EQ(result.cost, GetTankSpec(TankKind::reef).cost);
    EXPECT_EQ(result.expenditure, ExpenditureType::rideConstruction);
    EXPECT_EQ(gameState().park.cash, cashBefore - GetTankSpec(TankKind::reef).cost);
    ASSERT_NE(record(), nullptr);
    ASSERT_EQ(record()->tanks.size(), 1u);
    const auto& tank = record()->tanks.front();
    EXPECT_EQ(tank.kind, TankKind::reef);
    EXPECT_EQ(tank.water, kTankFull);
    EXPECT_EQ(tank.food, kTankFull);
    EXPECT_EQ(tank.denSecurity, kTankFull);
    EXPECT_TRUE(tank.stock.empty());
}

TEST_F(ZooAquariumActions, StockingChargesTheSpeciesPriceToAnimalTrade)
{
    build();
    ASSERT_EQ(addTank(TankKind::reef).error, GameActions::Status::ok);
    const auto cashBefore = gameState().park.cash;

    const auto result = stock(0, kClownfish, 4);

    ASSERT_EQ(result.error, GameActions::Status::ok);
    EXPECT_EQ(result.cost, 4 * kClownfishPrice);
    EXPECT_EQ(result.expenditure, ExpenditureType::animalTrade);
    EXPECT_EQ(gameState().park.cash, cashBefore - 4 * kClownfishPrice);
    EXPECT_EQ(countIn(0, kClownfish), 4u);
}

TEST_F(ZooAquariumActions, RefusesATargetThatIsNotAnAquarium)
{
    build();
    const auto missing = RideId::FromUnderlying(ride.ToUnderlying() + 1);
    const auto result = run(AquariumTankAddAction(missing, TankKind::reef));
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(MessageOf(result), STR_ZOO_NOT_AN_AQUARIUM);
    EXPECT_TRUE(GetZooState(gameState()).aquariums.aquariums.empty());
}

TEST_F(ZooAquariumActions, RefusesASeventhTank)
{
    build();
    for (size_t i = 0; i < kMaxTanksPerAquarium; i++)
        ASSERT_EQ(addTank(TankKind::jellyfish).error, GameActions::Status::ok);
    const auto cashBefore = gameState().park.cash;

    const auto result = addTank(TankKind::reef);

    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(MessageOf(result), STR_ZOO_AQUARIUM_NO_ROOM);
    EXPECT_EQ(record()->tanks.size(), kMaxTanksPerAquarium);
    EXPECT_EQ(gameState().park.cash, cashBefore);
}

TEST_F(ZooAquariumActions, RefusesASpeciesInTheWrongKindOfTank)
{
    build();
    ASSERT_EQ(addTank(TankKind::reef).error, GameActions::Status::ok);
    const auto result = stock(0, kShark, 1);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(MessageOf(result), STR_ZOO_WRONG_TANK_KIND);
    EXPECT_EQ(countIn(0, kShark), 0u);
}

TEST_F(ZooAquariumActions, RefusesStockPastTheTanksCapacity)
{
    build();
    ASSERT_EQ(addTank(TankKind::reef).error, GameActions::Status::ok);
    // A reef holds 24 load units; a clownfish is 2.
    EXPECT_EQ(MessageOf(stock(0, kClownfish, 13)), STR_ZOO_TANK_FULL);
    ASSERT_EQ(stock(0, kClownfish, 12).error, GameActions::Status::ok);
    const auto result = stock(0, kClownfish, 1);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(MessageOf(result), STR_ZOO_TANK_FULL);
    EXPECT_EQ(countIn(0, kClownfish), 12u);
}

TEST_F(ZooAquariumActions, RefusesASecondOctopusInADen)
{
    build();
    ASSERT_EQ(addTank(TankKind::octopusDen).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kOctopus, 1).error, GameActions::Status::ok);
    const auto result = stock(0, kOctopus, 1);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(MessageOf(result), STR_ZOO_TOO_MANY_OF_SPECIES);
    EXPECT_EQ(countIn(0, kOctopus), 1u);
}

TEST_F(ZooAquariumActions, RefusesAnUninventedSpecies)
{
    const std::array uninvented{ kShark };
    build(uninvented);
    ASSERT_EQ(addTank(TankKind::sharkTunnel).error, GameActions::Status::ok);
    const auto result = stock(0, kShark, 1);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(MessageOf(result), STR_ZOO_SPECIES_NOT_RESEARCHED);
    EXPECT_EQ(countIn(0, kShark), 0u);
}

TEST_F(ZooAquariumActions, RefusesALandSpecies)
{
    build();
    ASSERT_NE(context->GetObjectManager().LoadObject(kCapybara), nullptr);
    ASSERT_EQ(addTank(TankKind::reef).error, GameActions::Status::ok);
    const auto result = stock(0, kCapybara, 1);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(MessageOf(result), STR_ZOO_NOT_A_TANK_SPECIES);
}

TEST_F(ZooAquariumActions, RefusesATankThatDoesNotExist)
{
    build();
    ASSERT_EQ(addTank(TankKind::reef).error, GameActions::Status::ok);
    EXPECT_EQ(MessageOf(stock(1, kClownfish, 2)), STR_ZOO_NO_SUCH_TANK);
    EXPECT_EQ(MessageOf(run(AquariumTankRemoveAction(ride, 1))), STR_ZOO_NO_SUCH_TANK);
    EXPECT_EQ(record()->tanks.size(), 1u);
}

TEST_F(ZooAquariumActions, RefusesTakingOutMoreThanTheTankHolds)
{
    build();
    ASSERT_EQ(addTank(TankKind::jellyfish).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kMoonJelly, 4).error, GameActions::Status::ok);
    const auto result = stock(0, kMoonJelly, -5);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(MessageOf(result), STR_ZOO_NOT_ENOUGH_IN_TANK);
    EXPECT_EQ(countIn(0, kMoonJelly), 4u);
}

TEST_F(ZooAquariumActions, TakingOutStockAndTanksRefundsNothing)
{
    build();
    ASSERT_EQ(addTank(TankKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(addTank(TankKind::jellyfish).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    ASSERT_EQ(stock(1, kMoonJelly, 4).error, GameActions::Status::ok);
    const auto cashBefore = gameState().park.cash;

    const auto takenOut = stock(0, kClownfish, -2);
    ASSERT_EQ(takenOut.error, GameActions::Status::ok);
    EXPECT_EQ(takenOut.cost, 0);
    EXPECT_EQ(countIn(0, kClownfish), 4u);

    // Removing the reef releases its fish; the jellyfish tank moves up to index 0 with its stock.
    const auto removed = run(AquariumTankRemoveAction(ride, 0));
    ASSERT_EQ(removed.error, GameActions::Status::ok);
    EXPECT_EQ(removed.cost, 0);
    ASSERT_EQ(record()->tanks.size(), 1u);
    EXPECT_EQ(record()->tanks.front().kind, TankKind::jellyfish);
    EXPECT_EQ(countIn(0, kMoonJelly), 4u);
    EXPECT_EQ(countIn(0, kClownfish), 0u);
    EXPECT_EQ(gameState().park.cash, cashBefore);

    // The last stock row taken out leaves no empty row behind.
    ASSERT_EQ(stock(0, kMoonJelly, -4).error, GameActions::Status::ok);
    EXPECT_TRUE(record()->tanks.front().stock.empty());
}

TEST_F(ZooAquariumActions, RefusesAZeroChange)
{
    build();
    ASSERT_EQ(addTank(TankKind::reef).error, GameActions::Status::ok);
    EXPECT_EQ(stock(0, kClownfish, 0).error, GameActions::Status::invalidParameters);
}

TEST_F(ZooAquariumActions, TheVisitLengthsWithTanksAndSpecies)
{
    build();
    ASSERT_EQ(addTank(TankKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(addTank(TankKind::jellyfish).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 2).error, GameActions::Status::ok);
    ASSERT_EQ(stock(1, kMoonJelly, 4).error, GameActions::Status::ok);
    EXPECT_EQ(Sim::RideVisitTicks(gameState(), *GetRide(ride), 600), VisitTicks(2, 2));
}

TEST_F(ZooAquariumActions, DemolishingPrunesTheRecordSoAReusedIdStartsEmpty)
{
    build();
    ASSERT_EQ(addTank(TankKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 2).error, GameActions::Status::ok);

    ASSERT_EQ(run(GameActions::RideDemolishAction(ride, GameActions::RideModifyType::demolish)).error, GameActions::Status::ok);
    EXPECT_EQ(GetRide(ride), nullptr);
    EXPECT_EQ(record(), nullptr);

    ScriptedParkBuilder again(gameState(), *context, ScriptedParkBuilder::Mode::attach);
    again.ride(kAquariumObjectId).track(TrackElemType::flatTrack3x3, kCentre, 0, kGroundZ);
    const auto rebuilt = again.finish();
    ASSERT_TRUE(rebuilt.success) << rebuilt.error;
    ASSERT_EQ(rebuilt.rides.size(), 1u);
    EXPECT_EQ(rebuilt.rides.front(), ride) << "the new aquarium did not reuse the id";
    EXPECT_EQ(record(), nullptr);
    EXPECT_EQ(Sim::RideVisitTicks(gameState(), *GetRide(ride), 600), VisitTicks(0, 0));
}
