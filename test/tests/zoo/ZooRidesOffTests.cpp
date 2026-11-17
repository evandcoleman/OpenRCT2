/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// PLAN M8 acceptance: rides in old saves still simulate in a zoo park with rides off. Characterisation tests: the
// gates bypass ride construction, never ride simulation, so these pass from the start; a failure means a gate
// leaked into the simulation. The fixture is a real RCT2 save (small_park_with_ferris_wheel.sv6) that becomes a
// zoo park when a species is loaded, as a player selecting one in the editor would make it.

#include "../TestData.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/Date.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/park/ParkSetEntranceFeeAction.h>
#include <openrct2/actions/park/ParkSetParameterAction.h>
#include <openrct2/actions/ride/RideSetPriceAction.h>
#include <openrct2/actions/ride/RideSetStatusAction.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideManager.hpp>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint32_t kGuests = 12;
    constexpr money64 kRidePrice = 1.00_GBP;

    struct RideSnapshot
    {
        RideId id;
        ride_type_t type{};
        RideStatus status{};
        uint32_t totalCustomers{};
        money64 totalProfit{};
        std::vector<CoordsXYZ> vehicles;

        bool operator==(const RideSnapshot&) const = default;
    };

    std::vector<RideSnapshot> SnapshotRides(GameState_t& gameState)
    {
        std::vector<RideSnapshot> rides;
        for (auto& ride : RideManager(gameState))
        {
            RideSnapshot snapshot{ ride.id, ride.type, ride.status, ride.totalCustomers, ride.totalProfit, {} };
            for (size_t i = 0; i < ride.numTrains; i++)
            {
                for (auto* car = gameState.entities.getEntity<Vehicle>(ride.vehicles[i]); car != nullptr;
                     car = gameState.entities.getEntity<Vehicle>(car->next_vehicle_on_train))
                    snapshot.vehicles.push_back(car->getLocation());
            }
            rides.push_back(std::move(snapshot));
        }
        return rides;
    }
} // namespace

class ZooRidesOff : public ZooTestFixture
{
protected:
    // The ferris wheel park as a zoo park, opened with guests riding the ferris wheel at a price.
    void setUpPark(bool ridesEnabled)
    {
        ASSERT_TRUE(context->LoadParkFromFile(TestData::GetParkPath("small_park_with_ferris_wheel.sv6")))
            << "could not load small_park_with_ferris_wheel.sv6 (run from build/)";
        auto result = ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                          .loadObject(ScriptedParkBuilder::kDefaultSpecies)
                          .ridesEnabled(ridesEnabled)
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
        ASSERT_EQ(Sim::RidesHidden(gameState()), !ridesEnabled);

        seed();
        auto& gs = gameState();
        execute(GameActions::ParkSetParameterAction(GameActions::ParkParameter::open));
        execute(GameActions::ParkSetEntranceFeeAction(0));
        gs.park.flags.set(ParkFlag::unlockAllPrices);
        gs.cheats.ignoreRideIntensity = true;
        for (auto& ride : RideManager(gs))
        {
            execute(GameActions::RideSetStatusAction(ride.id, RideStatus::open));
            execute(GameActions::RideSetPriceAction(ride.id, kRidePrice, true));
        }
        for (uint32_t i = 0; i < kGuests; i++)
        {
            auto* guest = Park::GenerateGuest();
            ASSERT_NE(guest, nullptr);
            guest->cashInPocket = 100.00_GBP;
        }
    }

    void execute(const GameActions::GameAction& action)
    {
        const auto result = GameActions::Execute(&action, gameState());
        ASSERT_EQ(result.error, GameActions::Status::ok) << result.getErrorMessage();
    }

    // The entity checksum after each tick, until the month ends (awards and research then differ by design).
    std::vector<std::string> checksumsToMonthEnd(bool ridesEnabled, uint32_t ticksLeftInMonth)
    {
        setUpPark(ridesEnabled);
        auto& gs = gameState();
        gs.date.monthTicks = static_cast<uint16_t>(kTicksPerMonth - ticksLeftInMonth * 4);
        const auto month = gs.date.monthsElapsed;
        std::vector<std::string> checksums;
        while (gs.date.monthsElapsed == month)
        {
            tick(1);
            checksums.push_back(gs.entities.getAllEntitiesChecksum().toString());
        }
        return checksums;
    }
};

TEST_F(ZooRidesOff, EntityChecksumMatchesRidesOnUntilFirstMonth)
{
    constexpr uint32_t kTicksLeft = 3000;
    const auto hidden = checksumsToMonthEnd(false, kTicksLeft);
    const auto shown = checksumsToMonthEnd(true, kTicksLeft);
    ASSERT_GE(hidden.size(), kTicksLeft - 1);
    ASSERT_EQ(hidden.size(), shown.size());
    for (size_t i = 0; i < hidden.size(); i++)
        ASSERT_EQ(hidden[i], shown[i]) << "tick " << i;
}

TEST_F(ZooRidesOff, RidesKeepRunning)
{
    setUpPark(false);
    const auto before = SnapshotRides(gameState());
    ASSERT_FALSE(before.empty());
    constexpr uint32_t kDays = 30;
    std::vector<bool> moved(before.size());
    for (uint32_t day = 0; day < kDays; day++)
    {
        tickDays(1);
        const auto now = SnapshotRides(gameState());
        for (size_t i = 0; i < now.size(); i++)
            moved[i] = moved[i] || now[i].vehicles != before[i].vehicles;
    }
    const auto after = SnapshotRides(gameState());

    ASSERT_EQ(after.size(), before.size());
    for (size_t i = 0; i < after.size(); i++)
    {
        auto* ride = GetRide(after[i].id);
        ASSERT_NE(ride, nullptr);
        EXPECT_EQ(after[i].status, RideStatus::open) << "ride " << i;
        EXPECT_TRUE(moved[i]) << "ride " << i << "'s vehicles never moved";
        EXPECT_GT(after[i].totalCustomers, before[i].totalCustomers) << "ride " << i;
        EXPECT_GT(after[i].totalProfit, before[i].totalProfit) << "ride " << i;
        EXPECT_FALSE(ride->ratings.isNull()) << "ride " << i << " has ratings";
    }
    EXPECT_TRUE(Sim::RidesHidden(gameState()));
}

TEST_F(ZooRidesOff, SurvivesSaveReload)
{
    setUpPark(false);
    tickDays(5);
    const auto before = SnapshotRides(gameState());
    const auto entities = gameState().entities.getAllEntitiesChecksum().toString();
    MemoryStream ms;
    ParkFileExporter().Export(gameState(), ms, kParkFileNetCompressionLevel);
    ms.SetPosition(0);
    ASSERT_TRUE(context->LoadParkFromStream(&ms, ""));

    EXPECT_EQ(SnapshotRides(gameState()), before);
    EXPECT_EQ(gameState().entities.getAllEntitiesChecksum().toString(), entities);
    EXPECT_TRUE(Sim::RidesHidden(gameState()));
}
