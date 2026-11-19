/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/zoo/encounter/EncounterRules.h>
#include <vector>

using namespace OpenRCT2::Zoo;

namespace
{
    // A guest who would buy a price-30 encounter: 10 satisfaction points is exactly 30 (3 a point).
    GuestOffer WillingGuest()
    {
        return { .cash = 30, .satisfaction = 10, .hadEncounterThisVisit = false };
    }

    ServerCandidate Candidate(uint32_t id, uint8_t today = 0)
    {
        return { .id = id, .welfare = 200, .encountersToday = today };
    }
} // namespace

TEST(ZooEncounterRules, WillingAtItsBoundaries)
{
    constexpr money64 price = 30;
    EXPECT_TRUE(IsWilling(WillingGuest(), price));

    auto poor = WillingGuest();
    poor.cash = price - 1;
    EXPECT_FALSE(IsWilling(poor, price)) << "one short of the price in cash";

    auto glum = WillingGuest();
    glum.satisfaction = 9; // 27 < 30
    EXPECT_FALSE(IsWilling(glum, price));

    auto repeat = WillingGuest();
    repeat.hadEncounterThisVisit = true;
    EXPECT_FALSE(IsWilling(repeat, price)) << "one encounter a visit";

    auto rich = WillingGuest();
    rich.cash = 100000;
    rich.satisfaction = 255;
    EXPECT_TRUE(IsWilling(rich, price));
}

TEST(ZooEncounterRules, NoPickWithoutAnEligibleAnimal)
{
    EXPECT_EQ(PickServer({}), std::nullopt);

    std::vector<ServerCandidate> all;
    for (auto break_ : { 0, 1, 2, 3, 4, 5 })
    {
        auto candidate = Candidate(10 + break_);
        switch (break_)
        {
            case 0:
                candidate.isHoused = false;
                break;
            case 1:
                candidate.hasCondition = true;
                break;
            case 2:
                candidate.isInCare = true;
                break;
            case 3:
                candidate.isFlying = true;
                break;
            case 4:
                candidate.isSwimming = true;
                break;
            default:
                candidate.welfare = kServerMinWelfare - 1;
                break;
        }
        EXPECT_EQ(PickServer({ &candidate, 1 }), std::nullopt) << "reason " << break_;
        all.push_back(candidate);
    }
    EXPECT_EQ(PickServer(all), std::nullopt);

    auto atTheLine = Candidate(7);
    atTheLine.welfare = kServerMinWelfare;
    EXPECT_EQ(PickServer({ &atTheLine, 1 }), 7u);
}

TEST(ZooEncounterRules, PicksTheLeastUsedThenTheLowestId)
{
    const std::vector<ServerCandidate> animals = { Candidate(30, 2), Candidate(12, 3), Candidate(20, 2), Candidate(25, 5) };
    EXPECT_EQ(PickServer(animals), 20u) << "least used today (2), lowest id among the tied";

    auto shuffled = animals;
    std::reverse(shuffled.begin(), shuffled.end());
    EXPECT_EQ(PickServer(shuffled), 20u) << "independent of the order the candidates come in";

    auto ineligibleFirst = animals;
    ineligibleFirst[2].hasCondition = true;
    EXPECT_EQ(PickServer(ineligibleFirst), 30u);
}

TEST(ZooEncounterRules, StressRisesOverTheAllowanceAndRecovers)
{
    // Within the allowance a day only recovers.
    EXPECT_EQ(NextStress(0, 6, 6), 0);
    EXPECT_EQ(NextStress(20, 6, 6), 12);
    EXPECT_EQ(NextStress(5, 0, 6), 0) << "recovery floors at 0";
    // Each session over the allowance adds one step, less the day's recovery.
    EXPECT_EQ(NextStress(0, 7, 6), 0) << "one over: +8 less the day's 8";
    EXPECT_EQ(NextStress(0, 8, 6), 8);
    EXPECT_EQ(NextStress(4, 9, 6), 4 - 8 + 8 * 3);
    EXPECT_EQ(NextStress(10, 10, 6), kMaxStress) << "10 - 8 + 32 is capped";
    // Capped.
    EXPECT_EQ(NextStress(32, 20, 6), kMaxStress);
    EXPECT_EQ(NextStress(0, 255, 1), kMaxStress);
}

TEST(ZooEncounterRules, StressNeverMovesOutsideItsRange)
{
    for (int stress = 0; stress <= 255; stress += 5)
    {
        for (int today = 0; today <= 255; today += 17)
        {
            const auto next = NextStress(static_cast<uint8_t>(stress), static_cast<uint8_t>(today), 3);
            EXPECT_LE(next, kMaxStress) << stress << "," << today;
        }
    }
}

TEST(ZooEncounterRules, ApplyStressStaysInsideTheCapAndTheFloor)
{
    for (int welfare = 0; welfare <= 255; welfare++)
    {
        for (int stress = 0; stress <= kMaxStress; stress++)
        {
            const auto result = ApplyStress(static_cast<uint8_t>(welfare), static_cast<uint8_t>(stress));
            EXPECT_LE(result, welfare) << "never above the D-1001 capped welfare";
            EXPECT_GE(result, std::max(0, welfare - 32)) << "never more than 32 down";
            EXPECT_EQ(result, std::max(0, welfare - stress)) << welfare << "," << stress;
        }
    }
    // A stress past the cap is treated as the cap.
    EXPECT_EQ(ApplyStress(200, 255), 200 - kMaxStress);
    EXPECT_EQ(ApplyStress(10, 32), 0);
}
