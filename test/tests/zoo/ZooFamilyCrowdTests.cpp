/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3531: a zoo's guests are a family crowd. Upstream draws every guest's minimum intensity from 0 to 4 (half of them
// get 4), so in a zoo, whose rides are all gentle, half the guests said "I want something more thrilling" at the
// carousel and never rode anything. Zoo parks now generate guests with no minimum and keep the upstream spread of
// maximums; upstream parks keep upstream's draw.

#include "ZooTestFixture.h"

#include <array>
#include <cstdlib>
#include <iostream>
#include <map>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/guest/FamilyCrowd.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kCarousel = "rct2.ride.mgr1";
    constexpr uint8_t kLandHeight = 14;
    constexpr TileCoordsXY kCentre{ 10, 10 };
    constexpr TileCoordsXY kEntrance{ 10, 8 };
    constexpr TileCoordsXY kExit{ 10, 12 };
    constexpr uint32_t kPopulation = 400;
    constexpr uint32_t kTicksToRate = 4000;

    using Histogram = std::map<int, uint32_t>; // intensity -> guests

    Histogram MinimumsOf(const std::vector<Guest*>& guests)
    {
        Histogram out;
        for (const auto* guest : guests)
            out[guest->intensity.getMinimum()]++;
        return out;
    }

    Histogram MaximumsOf(const std::vector<Guest*>& guests)
    {
        Histogram out;
        for (const auto* guest : guests)
            out[guest->intensity.getMaximum()]++;
        return out;
    }

    std::string Show(const Histogram& histogram)
    {
        std::string out;
        for (const auto& [value, count] : histogram)
            out += std::to_string(value) + ":" + std::to_string(count) + " ";
        return out;
    }
} // namespace

TEST(ZooFamilyIntensity, DropsTheMinimumAndKeepsTheMaximum)
{
    for (uint8_t maximum : { 3, 4, 5, 6, 15 })
    {
        const auto family = FamilyIntensity(IntensityRange(4, maximum));
        EXPECT_EQ(family.getMinimum(), kFamilyMinimumIntensity) << "maximum " << int(maximum);
        EXPECT_EQ(family.getMaximum(), maximum);
    }
}

class ZooFamilyCrowd : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        seed();
    }

    std::vector<Guest*> generate(uint32_t count)
    {
        std::vector<Guest*> guests;
        const CoordsXYZ at{ 3 * kCoordsXYStep + 16, 3 * kCoordsXYStep + 16, 224 };
        for (uint32_t i = 0; i < count; i++)
        {
            auto* guest = Guest::generate(at);
            if (guest == nullptr)
                break;
            guests.push_back(guest);
        }
        return guests;
    }
};

TEST_F(ZooFamilyCrowd, EveryZooGuestIsWillingToTakeAGentleRide)
{
    auto built = ScriptedParkBuilder(gameState(), *context)
                     .map(20, 20)
                     .flatLand(kLandHeight)
                     .ownAll()
                     .loadObject(ScriptedParkBuilder::kDefaultSpecies)
                     .finish();
    ASSERT_TRUE(built.success) << built.error;
    const auto guests = generate(kPopulation);
    ASSERT_EQ(guests.size(), kPopulation);
    std::cout << "zoo guests, minimum intensity: " << Show(MinimumsOf(guests)) << "\n"
              << "zoo guests, maximum intensity: " << Show(MaximumsOf(guests)) << "\n";
    for (const auto* guest : guests)
        ASSERT_EQ(guest->intensity.getMinimum(), 0);
    // The maximum keeps its spread: the timid (3..6) and the bold (15) are both in the crowd.
    const auto maximums = MaximumsOf(guests);
    EXPECT_GE(maximums.size(), 4u);
    EXPECT_GT(maximums.count(15), 0u);
    EXPECT_GT(maximums.count(3), 0u);
}

TEST_F(ZooFamilyCrowd, AnUpstreamParkKeepsTheUpstreamSpread)
{
    // No species loaded: not a zoo park, so the upstream draw (minimum 0..4, half the guests at 4) stands.
    auto built = ScriptedParkBuilder(gameState(), *context)
                     .map(20, 20)
                     .flatLand(kLandHeight)
                     .ownAll()
                     .unloadSpecies(ScriptedParkBuilder::kEverySpeciesObject)
                     .finish();
    ASSERT_TRUE(built.success) << built.error;
    const auto guests = generate(kPopulation);
    ASSERT_EQ(guests.size(), kPopulation);
    const auto minimums = MinimumsOf(guests);
    std::cout << "upstream guests, minimum intensity: " << Show(minimums) << "\n";
    EXPECT_EQ(minimums.size(), 5u);
    EXPECT_GT(minimums.at(4), kPopulation / 3);
}

TEST_F(ZooFamilyCrowd, TheCarouselIsWithinEveryZooGuestsMinimum)
{
    if (std::getenv("ZOO_NO_RCT2") != nullptr)
        GTEST_SKIP() << "RCT2 mode only (D-3226)";
    if (context->GetObjectRepository().FindObject(kCarousel) == nullptr)
        GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
    ScriptedParkBuilder builder(gameState(), *context);
    builder.map(20, 20)
        .flatLand(kLandHeight)
        .ownAll()
        .loadObject(ScriptedParkBuilder::kDefaultSpecies)
        .ridesEnabled(true)
        .pathLine({ 3, 7 }, { 14, 7 })
        .pathLine({ 14, 7 }, { 14, 13 })
        .pathLine({ 14, 13 }, { 10, 13 });
    const auto z = MapGetSurfaceElementAt(kCentre)->getBaseZ();
    builder.ride(kCarousel)
        .track(TrackElemType::flatTrack3x3, kCentre, 0, z)
        .rideEntrance(kEntrance)
        .rideExit(kExit)
        .openRide()
        .boardRiders({ 3, 7 }, 2);
    const auto built = builder.finish();
    ASSERT_TRUE(built.success) << built.error;
    gameState().cheats.disableAllBreakdowns = true;
    auto* carousel = GetRide(built.rides.front());
    ASSERT_NE(carousel, nullptr);
    for (uint32_t i = 0; i < kTicksToRate && !RideHasRatings(*carousel); i++)
        tick(1);
    ASSERT_TRUE(RideHasRatings(*carousel)) << "the carousel was never rated";

    // The rule the guests apply at the ride (Guest::shouldGoOnRide): a ride below minimum * 100 - happiness is "not
    // thrilling enough". Every generated guest, at its happiness, must be inside it.
    const auto guests = generate(kPopulation);
    ASSERT_EQ(guests.size(), kPopulation);
    uint32_t tooTame = 0;
    for (const auto* guest : guests)
    {
        if (carousel->ratings.intensity < guest->intensity.getMinimum() * 100 - guest->happiness)
            tooTame++;
    }
    std::cout << "carousel intensity " << carousel->ratings.intensity << ", guests it is too tame for: " << tooTame << "/"
              << kPopulation << "\n";
    EXPECT_EQ(tooTame, 0u);
}
