/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../TestData.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/peep/GuestAttractionChoice.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideAttractionProvider.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    // One tick settles the loaded guests; plenty are walking with no heading by then.
    constexpr uint32_t kWarmUpTicks = 1;

    struct RandState
    {
        uint32_t s0{};
        uint32_t s1{};
        bool operator==(const RandState&) const = default;
    };

    RandState CurrentRand()
    {
        return { ScenarioRandState().s0, ScenarioRandState().s1 };
    }

    void RestoreRand(const RandState& state)
    {
        ScenarioRandSeed(state.s0, state.s1);
    }
} // namespace

// The ride adapter must choose exactly what upstream's best-ride search chooses (D-1501).
class ZooSeamRideChoice : public ZooTestFixture
{
protected:
    // Walking, in-park guests of EverythingPark with no ride heading, after a warm-up.
    std::vector<Guest*> loadWalkers()
    {
        std::vector<Guest*> walkers;
        if (!context->LoadParkFromFile(TestData::GetParkPath("EverythingPark.park")))
            return walkers;
        seed();
        tick(kWarmUpTicks);
        for (auto* guest : EntityList<Guest>())
        {
            if (guest->state == PeepState::walking && !guest->outsideOfPark && guest->guestHeadingToRideId.IsNull()
                && !guest->hasFoodOrDrink() && !guest->peepFlags.has(PeepFlag::leavingPark))
                walkers.push_back(guest);
        }
        return walkers;
    }
};

TEST_F(ZooSeamRideChoice, CandidateIsUpstreamsBestRideAtItsExcitement)
{
    const auto walkers = loadWalkers();
    ASSERT_FALSE(walkers.empty()) << "EverythingPark.park has no walking guests to choose for";
    RideAttractionProvider provider;
    uint32_t withRide = 0;
    for (auto* guest : walkers)
    {
        const auto start = CurrentRand();
        const auto* upstream = GuestFindBestRideToGoOn(*guest);
        const auto upstreamRand = CurrentRand();
        RestoreRand(start);

        std::vector<Sim::AttractionCandidate> candidates;
        provider.appendCandidates(gameState(), *guest, candidates);

        EXPECT_EQ(CurrentRand(), upstreamRand);
        if (upstream == nullptr)
        {
            EXPECT_TRUE(candidates.empty());
            continue;
        }
        withRide++;
        ASSERT_EQ(candidates.size(), 1u);
        EXPECT_EQ(candidates[0].ref, (Sim::AttractionRef{ Sim::AttractionKind::ride, upstream->id.ToUnderlying() }));
        EXPECT_EQ(candidates[0].draw, std::max<int32_t>(upstream->ratings.excitement, 1));
    }
    EXPECT_GT(withRide, 0u);
}

TEST_F(ZooSeamRideChoice, RidesOnlyParkPicksTheSameHeadingAndRandomDraws)
{
    const auto walkers = loadWalkers();
    ASSERT_FALSE(walkers.empty()) << "EverythingPark.park has no walking guests to choose for";
    uint32_t headed = 0;
    for (auto* guest : walkers)
    {
        const auto start = CurrentRand();
        const auto* upstream = GuestFindBestRideToGoOn(*guest);
        const auto upstreamRand = CurrentRand();
        RestoreRand(start);

        GuestPickAttractionToGoOn(*guest);

        EXPECT_EQ(CurrentRand(), upstreamRand);
        const auto expected = upstream == nullptr ? RideId::GetNull() : upstream->id;
        EXPECT_EQ(guest->guestHeadingToRideId, expected);
        if (!expected.IsNull())
        {
            headed++;
            EXPECT_EQ(guest->guestIsLostCountdown, 200);
        }
    }
    EXPECT_GT(headed, 0u);
}

TEST_F(ZooSeamRideChoice, RideProviderIsRegisteredBeforeEveryModule)
{
    auto& attractions = context->GetSimModules().attractions();
    ASSERT_FALSE(attractions.empty());
    EXPECT_NE(dynamic_cast<const RideAttractionProvider*>(attractions.providers().front()), nullptr);
}
