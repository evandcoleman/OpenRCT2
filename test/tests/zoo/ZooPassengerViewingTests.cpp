/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M18 step 10 (D-2807): riders watch the animals from the ride. Every 32 ticks, a car within one tile of a pen with
// animals gives each of its riders half the satisfaction of a view from the fence and, once per cooldown, the view
// itself: the pen's view count, the guest's history and M17's species thought. Nothing new is saved.

#include "ZooRideFixture.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/guest/EnclosureAttractionProvider.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/object/AnimalObject.h>

#include <array>
#include <map>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr std::string_view kZebra = "zoo.animal.zebra";
    constexpr std::string_view kSteelFence = "zoo.wall.fence_steel";
    constexpr uint8_t kLandHeight = 14;
    constexpr int32_t kGroundZ = kLandHeight * kCoordsZStep;
    constexpr uint32_t kRiders = 6;
    constexpr uint32_t kRideTicks = 4800;
    constexpr std::array<TileCoordsXY, 4> kOverPenZebras = { TileCoordsXY{ 10, 20 }, { 13, 23 }, { 14, 21 }, { 10, 23 } };
    constexpr std::array<TileCoordsXY, 4> kFarPenZebras = { TileCoordsXY{ 23, 20 }, { 26, 23 }, { 27, 21 }, { 23, 23 } };

    enum class Pen : uint8_t
    {
        zebrasUnderTrack,
        grassUnderTrack,
        zebrasFarAway,
    };
} // namespace

class ZooPassengerViewing : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kMonorail) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
        seed();
    }

    ScriptedParkResult build(Pen pen)
    {
        const bool far = pen == Pen::zebrasFarAway;
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(kRideThroughMapSize, kRideThroughMapSize)
            .flatLand(kLandHeight)
            .ownAll()
            .fenceRect(far ? kFarPenFrom : kRideThroughPenFrom, far ? kFarPenTo : kRideThroughPenTo, kSteelFence)
            .pathLine({ 6, 32 }, { 8, 32 })
            .pathLine({ 6, 33 }, kRideThroughRidersFrom)
            .ride(kMonorail)
            .trackRun(
                MonorailLoopPieces(kRideThroughFlatsA, kRideThroughOverFlats), kRideThroughStation, kLoopDirection, kGroundZ)
            .rideEntrance(kRideThroughStation + kOutside)
            .rideExit({ kRideThroughStation.x + 2, kRideThroughStation.y + kOutside.y })
            .openRide();
        if (pen != Pen::grassUnderTrack)
            for (const auto& tile : far ? kFarPenZebras : kOverPenZebras)
                builder.animal(tile, kZebra);
        builder.boardRiders(kRideThroughRidersFrom, kRiders);
        auto result = builder.finish();
        EXPECT_TRUE(result.success) << result.error;
        return result;
    }

    // Keeps the zebras fed and watered, so the pen's appeal holds still.
    void ride(uint32_t ticks)
    {
        for (uint32_t i = 0; i < ticks; i++)
        {
            for (auto* animal : EntityList<Animal>())
            {
                animal->fullness = Animal::kMaxNeed;
                animal->thirst = Animal::kMaxNeed;
            }
            tick(1);
        }
    }

    uint32_t penViews()
    {
        uint32_t views = 0;
        for (const auto& pen : GetZooState(gameState()).enclosures.all())
            views += pen.stats.views;
        return views;
    }

    static bool hasAnimalThought(const Guest& guest)
    {
        return std::any_of(guest.thoughts.begin(), guest.thoughts.end(), [](const PeepThought& thought) {
            return thought.type == PeepThoughtType::animalsHappy || thought.type == PeepThoughtType::animalsUnhappy;
        });
    }

    std::vector<Guest*> riders(const ScriptedParkResult& result)
    {
        std::vector<Guest*> all;
        for (const auto id : result.riders)
            if (auto* guest = gameState().entities.getEntity<Guest>(id))
                all.push_back(guest);
        return all;
    }

    SpeciesLookup speciesLookup()
    {
        return [this](ObjectEntryIndex index) {
            return context->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        };
    }
};

// Riders on the monorail over the zebras view the pen and think about the animals; nobody stands at its fence.
TEST_F(ZooPassengerViewing, RidersWatchTheZebrasFromTheTrain)
{
    const auto result = build(Pen::zebrasUnderTrack);
    ride(kRideTicks);
    const auto* ride = GetRide(result.rides.front());
    ASSERT_GT(ride->totalCustomers, 0u) << "the riders rode";
    EXPECT_GT(penViews(), 0u);
    const auto all = riders(result);
    EXPECT_TRUE(std::any_of(all.begin(), all.end(), [](const Guest* g) { return hasAnimalThought(*g); }));
}

// Each rider's happiness gain over the pen stretch: from the loaded train reaching the ramp before the pen to it
// reaching the one after. The ride's own satisfaction (and step 9's view bonus to its excitement) lands only at the
// exit, so over grass the gain is what riding alone does, and over zebras it adds what the riders saw.
TEST_F(ZooPassengerViewing, RidersGainHappinessOverThePen)
{
    const auto gainOverThePen = [this](Pen pen) {
        const auto result = build(pen);
        const auto loadedTrainAt = [](const TileCoordsXY& tile) {
            for (const auto* vehicle : EntityList<Vehicle>())
                if (vehicle->num_peeps > 0 && TileCoordsXY(CoordsXY{ vehicle->x, vehicle->y }) == tile)
                    return true;
            return false;
        };
        const auto rideUntil = [&](const TileCoordsXY& tile) {
            for (uint32_t t = 0; t < kRideTicks && !loadedTrainAt(tile); t++)
                ride(1);
            return loadedTrainAt(tile);
        };
        // Side B climbs toward -y: the ramp before the pen is y 25, the one after it y 18.
        EXPECT_TRUE(rideUntil({ 12, kRideThroughPenTo.y + 1 })) << "a loaded train reached the pen";
        std::map<EntityId, int32_t> before;
        for (const auto* guest : riders(result))
            if (guest->state == PeepState::onRide)
                before[guest->id] = guest->happinessTarget;
        EXPECT_TRUE(rideUntil({ 12, kRideThroughPenFrom.y - 1 })) << "and left it";
        int32_t gain = 0;
        for (const auto& [id, happiness] : before)
            gain += gameState().entities.getEntity<Guest>(id)->happinessTarget - happiness;
        EXPECT_FALSE(before.empty()) << "riders are on the train";
        return gain;
    };
    const auto grass = gainOverThePen(Pen::grassUnderTrack);
    const auto zebras = gainOverThePen(Pen::zebrasUnderTrack);
    RecordProperty("gainGrass", grass);
    RecordProperty("gainZebras", zebras);
    EXPECT_GT(zebras, grass);
}

// A rider counts as one view per cooldown (D-805): the second call within it does nothing.
TEST_F(ZooPassengerViewing, OneViewPerCooldown)
{
    const auto result = build(Pen::zebrasUnderTrack);
    tick(1);
    const auto& pens = GetZooState(gameState()).enclosures.all();
    ASSERT_EQ(pens.size(), 1u);
    auto* guest = riders(result).front();
    const auto happiness = guest->happinessTarget;
    EnclosureAttractionProvider provider(speciesLookup());
    EXPECT_TRUE(provider.viewFromRide(gameState(), pens.front().id, *guest));
    EXPECT_GT(guest->happinessTarget, happiness);
    EXPECT_TRUE(hasAnimalThought(*guest));
    const auto afterFirst = guest->happinessTarget;
    EXPECT_FALSE(provider.viewFromRide(gameState(), pens.front().id, *guest)) << "still cooling down";
    EXPECT_EQ(guest->happinessTarget, afterFirst);
    EXPECT_EQ(penViews(), 1u);
}

TEST_F(ZooPassengerViewing, RideFarFromThePenGivesNoView)
{
    const auto result = build(Pen::zebrasFarAway);
    ride(kRideTicks);
    ASSERT_GT(GetRide(result.rides.front())->totalCustomers, 0u) << "the riders rode";
    EXPECT_EQ(penViews(), 0u);
    for (const auto* guest : riders(result))
        EXPECT_FALSE(hasAnimalThought(*guest));
}
