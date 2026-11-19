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
#include <openrct2/zoo/welfare/Welfare.h>

using namespace OpenRCT2::Zoo;

TEST(ZooWelfare, AllNeedsMetGivesFullWelfare)
{
    const auto result = ComputeWelfare(AnimalNeeds{});
    EXPECT_EQ(result.welfare, 255);
    EXPECT_EQ(result.weightedMean, 255);
    EXPECT_EQ(result.cap, 255);
}

TEST(ZooWelfare, WeightedMeanFollowsTheNeedWeights)
{
    // M5 (D-14xx): food 20 %, water 20 %, space 12 %, enrichment 12 %, health 16 %, habitat 12 %, social 8 %.
    const AnimalNeeds needs{ 200, 200, 200, 200, 200, 200, 200 };
    EXPECT_EQ(ComputeWelfare(needs).weightedMean, 200);

    const AnimalNeeds noSpace{ 255, 255, 155, 255, 255 };
    const auto result = ComputeWelfare(noSpace);
    EXPECT_EQ(result.weightedMean, 243); // 255 - 0.12 x 100
    EXPECT_EQ(result.contributions[static_cast<size_t>(AnimalNeed::space)], 18);

    const AnimalNeeds poorHabitat{ 255, 255, 255, 255, 255, 55, 255 };
    EXPECT_EQ(ComputeWelfare(poorHabitat).weightedMean, 231); // 255 - 0.12 x 200
    const AnimalNeeds stressed{ 255, 255, 255, 255, 255, 255, 55 };
    EXPECT_EQ(ComputeWelfare(stressed).weightedMean, 239); // 255 - 0.08 x 200
}

TEST(ZooWelfare, WorstNeedCapsWelfare)
{
    // Water nearly gone: the mean is still high, but the animal can't be well.
    const AnimalNeeds thirsty{ 255, 10, 255, 255, 255 };
    const auto result = ComputeWelfare(thirsty);
    EXPECT_GT(result.weightedMean, 180);
    EXPECT_EQ(result.cap, 10 + kWorstNeedAllowance);
    EXPECT_EQ(result.welfare, result.cap);
    EXPECT_EQ(result.limitingNeed, AnimalNeed::water);
}

// M23 (D-3314): stress comes off the D-1001 capped welfare, so it never lifts welfare past the cap and never costs more
// than kMaxStress.
TEST(ZooWelfare, StressLowersWelfareByExactlyItsAmountInsideTheCap)
{
    const AnimalNeeds healthy{ 255, 255, 255, 255, 255, 255, 255 };
    EXPECT_EQ(ComputeWelfare(healthy, 0).welfare, 255);
    EXPECT_EQ(ComputeWelfare(healthy, kMaxStress).welfare, 255 - kMaxStress);

    // Capped: the water need caps welfare at 74; stress comes off that, not off the mean.
    const AnimalNeeds thirsty{ 255, 10, 255, 255, 255, 255, 255 };
    const auto capped = ComputeWelfare(thirsty);
    ASSERT_EQ(capped.welfare, capped.cap);
    const auto stressed = ComputeWelfare(thirsty, kMaxStress);
    EXPECT_EQ(stressed.welfare, capped.welfare - kMaxStress);
    EXPECT_EQ(stressed.cap, capped.cap) << "the cap itself is the need's";
    EXPECT_EQ(stressed.weightedMean, capped.weightedMean);

    // Floored: stress 32 on a welfare of 20 leaves 0, which is min(32, 20) down.
    const AnimalNeeds failing{ 20, 20, 20, 20, 20, 20, 20 };
    const auto base = ComputeWelfare(failing).welfare;
    ASSERT_EQ(base, 20);
    EXPECT_EQ(ComputeWelfare(failing, kMaxStress).welfare, base - std::min<int>(kMaxStress, base));
}

TEST(ZooWelfare, NeedWeightsSumToOneHundred)
{
    uint32_t sum = 0;
    for (const auto weight : kNeedWeights)
        sum += weight;
    EXPECT_EQ(sum, 100u);
}

TEST(ZooWelfare, HabitatOrSocialCanBeTheLimitingNeed)
{
    const auto result = ComputeWelfare(AnimalNeeds{ 255, 255, 255, 255, 255, 40, 200 });
    EXPECT_EQ(result.limitingNeed, AnimalNeed::habitat);
    EXPECT_EQ(result.welfare, 40 + kWorstNeedAllowance);
    EXPECT_EQ(ComputeWelfare(AnimalNeeds{ 255, 255, 255, 255, 255, 255, 30 }).limitingNeed, AnimalNeed::social);
}

TEST(ZooWelfare, LimitingNeedTieGoesToFirstNeed)
{
    const AnimalNeeds needs{ 255, 255, 100, 100, 255 };
    EXPECT_EQ(ComputeWelfare(needs).limitingNeed, AnimalNeed::space);
}

TEST(ZooWelfare, SpaceTargetScalesWithTilesPerAnimal)
{
    EXPECT_EQ(SpaceTarget(25, 3, 4), 255);  // 25 tiles for 12 needed
    EXPECT_EQ(SpaceTarget(12, 3, 4), 255);  // exactly enough
    EXPECT_EQ(SpaceTarget(6, 3, 4), 127);   // half
    EXPECT_EQ(SpaceTarget(4, 3, 4), 85);    // a third
    EXPECT_EQ(SpaceTarget(4, 0, 4), 255);   // nobody to crowd
    EXPECT_EQ(SpaceTarget(1, 50, 0), 255);  // species with no space need
}

TEST(ZooWelfare, EnrichmentTargetScalesWithItems)
{
    EXPECT_EQ(EnrichmentTarget(0, 2), 0);
    EXPECT_EQ(EnrichmentTarget(1, 2), 127);
    EXPECT_EQ(EnrichmentTarget(2, 2), 255);
    EXPECT_EQ(EnrichmentTarget(9, 2), 255);
    EXPECT_EQ(EnrichmentTarget(0, 0), 255);
}

TEST(ZooWelfare, DriftMovesTowardTargetWithoutOvershoot)
{
    EXPECT_EQ(DriftToward(100, 200, 4), 104);
    EXPECT_EQ(DriftToward(100, 0, 4), 96);
    EXPECT_EQ(DriftToward(100, 102, 4), 102);
    EXPECT_EQ(DriftToward(100, 98, 4), 98);
    EXPECT_EQ(DriftToward(100, 100, 4), 100);
}

TEST(ZooWelfare, HealthFallsWhenStarvingOrParchedAndRecoversWhenFed)
{
    EXPECT_EQ(NextHealth(200, kCriticalNeed - 1, 255), 200 - kHealthLossPerUpdate);
    EXPECT_EQ(NextHealth(200, 255, kCriticalNeed - 1), 200 - kHealthLossPerUpdate);
    EXPECT_EQ(NextHealth(1, 0, 0), 0);
    EXPECT_EQ(NextHealth(200, kHealthyNeed, kHealthyNeed), 200 + kHealthGainPerUpdate);
    EXPECT_EQ(NextHealth(255, 255, 255), 255);
    // Between critical and healthy: holds steady.
    EXPECT_EQ(NextHealth(200, kCriticalNeed, kHealthyNeed - 1), 200);
}

TEST(ZooWelfare, ThoughtsListEveryUnmetNeedMostPressingFirst)
{
    AnimalThoughtInputs inputs;
    inputs.needs = { 50, 60, 100, 100, 100, 100, 100 };
    inputs.welfare = 80;
    inputs.isHoused = false;
    inputs.hungryThreshold = 96;
    inputs.thirstyThreshold = 128;
    const std::vector<AnimalThought> expected{ AnimalThought::escaped, AnimalThought::hungry,   AnimalThought::thirsty,
                                               AnimalThought::unwell,  AnimalThought::cramped,  AnimalThought::bored,
                                               AnimalThought::homesick, AnimalThought::stressed };
    EXPECT_EQ(AnimalThoughtsFor(inputs), expected);
}

TEST(ZooWelfare, ContentOnlyWithoutComplaintsAndHighWelfare)
{
    AnimalThoughtInputs inputs;
    inputs.welfare = 255;
    inputs.hungryThreshold = 96;
    inputs.thirstyThreshold = 128;
    EXPECT_EQ(AnimalThoughtsFor(inputs), std::vector<AnimalThought>{ AnimalThought::content });

    inputs.welfare = kContentWelfare - 1;
    EXPECT_TRUE(AnimalThoughtsFor(inputs).empty());
}

TEST(ZooWelfare, GuestsReactToMeanWelfare)
{
    EXPECT_EQ(ViewReactionFor(255), ViewReaction::happy);
    EXPECT_EQ(ViewReactionFor(kGuestHappyWelfare), ViewReaction::happy);
    EXPECT_EQ(ViewReactionFor(kGuestHappyWelfare - 1), ViewReaction::none);
    EXPECT_EQ(ViewReactionFor(kGuestSadWelfare), ViewReaction::none);
    EXPECT_EQ(ViewReactionFor(kGuestSadWelfare - 1), ViewReaction::sad);
}
