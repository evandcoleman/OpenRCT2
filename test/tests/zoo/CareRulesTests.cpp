/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <gtest/gtest.h>
#include <memory>
#include <openrct2/zoo/care/Care.h>
#include <openrct2/zoo/welfare/Welfare.h>
#include <vector>

using namespace OpenRCT2::Zoo;

namespace
{
    // xorshift32: a fixed, seedable stand-in for ScenarioRand.
    CareRng SeededRng(uint32_t seed, uint32_t* draws = nullptr)
    {
        auto state = std::make_shared<uint32_t>(seed == 0 ? 1u : seed);
        return [state, draws](uint32_t max) -> uint32_t {
            if (draws != nullptr)
                (*draws)++;
            auto& s = *state;
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            return max == 0 ? 0 : s % max;
        };
    }

    // Always returns `value` (clamped below max).
    CareRng FixedRng(uint32_t value)
    {
        return [value](uint32_t max) -> uint32_t { return max == 0 ? 0 : std::min(value, max - 1); };
    }

    CareRecord Healthy()
    {
        CareRecord r;
        r.hasCare = true;
        return r;
    }

    constexpr int kNeedsUpdatesPerDay = 4; // a game day is about 512 ticks, a needs update every 128
} // namespace

TEST(ZooCare, HealthyAnimalRollsBaseChance)
{
    const CareParams params;
    const CareInputs healthy;
    EXPECT_EQ(IllnessChance(params, healthy), params.illnessChance);
    EXPECT_EQ(InjuryChance(params, healthy), params.injuryChance);

    // The draw picks a band: illness first, then injury, then nothing.
    EXPECT_EQ(RollCondition(params, healthy, 0), AnimalCondition::ill);
    EXPECT_EQ(RollCondition(params, healthy, params.illnessChance - 1), AnimalCondition::ill);
    EXPECT_EQ(RollCondition(params, healthy, params.illnessChance), AnimalCondition::injured);
    EXPECT_EQ(RollCondition(params, healthy, params.illnessChance + params.injuryChance - 1), AnimalCondition::injured);
    EXPECT_EQ(RollCondition(params, healthy, params.illnessChance + params.injuryChance), AnimalCondition::none);
    EXPECT_EQ(RollCondition(params, healthy, kCareChanceScale - 1), AnimalCondition::none);

    // One draw per day for every animal of a care species, whatever its state; none for a species without care.
    uint32_t draws = 0;
    const auto rng = SeededRng(7, &draws);
    auto ill = Healthy();
    ill.condition = AnimalCondition::ill;
    (void)AdvanceCareDay(&params, Healthy(), rng);
    (void)AdvanceCareDay(&params, ill, rng);
    EXPECT_EQ(draws, 2u);
    (void)AdvanceCareDay(nullptr, Healthy(), rng);
    EXPECT_EQ(draws, 2u);

    EXPECT_EQ(AnimalConditionName(AnimalCondition::none), "none");
    EXPECT_EQ(AnimalConditionName(AnimalCondition::ill), "ill");
    EXPECT_EQ(AnimalConditionName(AnimalCondition::injured), "injured");
}

TEST(ZooCare, NeglectRaisesIllness)
{
    const CareParams params;
    CareInputs lowWelfare;
    lowWelfare.welfare = kIllnessNeglectThreshold - 1;
    EXPECT_EQ(IllnessChance(params, lowWelfare), params.illnessChance * kIllnessNeglectFactor);
    CareInputs lowHealth;
    lowHealth.health = kIllnessNeglectThreshold - 1;
    EXPECT_EQ(IllnessChance(params, lowHealth), params.illnessChance * kIllnessNeglectFactor);
    CareInputs atThreshold;
    atThreshold.welfare = kIllnessNeglectThreshold;
    atThreshold.health = kIllnessNeglectThreshold;
    EXPECT_EQ(IllnessChance(params, atThreshold), params.illnessChance);

    CareInputs dirty;
    dirty.dungPenalty = kIllnessDungPenalty;
    EXPECT_EQ(IllnessChance(params, dirty), params.illnessChance * kIllnessDungFactor);
    dirty.welfare = 0;
    EXPECT_EQ(IllnessChance(params, dirty), params.illnessChance * kIllnessDungFactor * kIllnessNeglectFactor);

    CareInputs boosted;
    boosted.illnessBoost = 8;
    EXPECT_EQ(IllnessChance(params, boosted), params.illnessChance * 8u);

    // Never past certainty.
    CareParams certain;
    certain.illnessChance = 60000;
    EXPECT_EQ(IllnessChance(certain, dirty), kCareChanceScale);

    // Escaped or stressed animals get hurt more often; neglect does not change the injury chance.
    CareInputs escaped;
    escaped.escaped = true;
    EXPECT_EQ(InjuryChance(params, escaped), params.injuryChance * kInjuryRiskFactor);
    CareInputs stressed;
    stressed.social = kInjuryStressedSocial;
    EXPECT_EQ(InjuryChance(params, stressed), params.injuryChance * kInjuryRiskFactor);
    EXPECT_EQ(InjuryChance(params, lowWelfare), params.injuryChance);

    // Illness and injury share one draw: the injury band starts after the (boosted) illness band.
    EXPECT_EQ(RollCondition(params, lowWelfare, params.illnessChance * kIllnessNeglectFactor - 1), AnimalCondition::ill);
    EXPECT_EQ(RollCondition(params, lowWelfare, params.illnessChance * kIllnessNeglectFactor), AnimalCondition::injured);
}

TEST(ZooCare, IllHealthFallsToDeath)
{
    const CareParams params;
    uint8_t health = 255;
    int updates = 0;
    while (!DiesOfCondition(AnimalCondition::ill, health))
    {
        const auto recovered = NextHealth(health, 255, 255); // well fed and watered
        const auto next = ConditionHealth(params, AnimalCondition::ill, health, recovered);
        ASSERT_LT(next, health) << "an ill animal never recovers";
        health = next;
        updates++;
        ASSERT_LT(updates, 1000);
    }
    EXPECT_EQ(health, 0);
    // About three weeks from full health (D-2103).
    EXPECT_EQ(updates, 85);
    EXPECT_GE(updates / kNeedsUpdatesPerDay, 20);

    // Starving and ill: both losses apply.
    EXPECT_EQ(ConditionHealth(params, AnimalCondition::ill, 100, NextHealth(100, 0, 255)), 100 - kHealthLossPerUpdate - 3);
    EXPECT_FALSE(DiesOfCondition(AnimalCondition::none, 0));
    EXPECT_FALSE(DiesOfCondition(AnimalCondition::ill, 1));
}

TEST(ZooCare, InjuryCapsHealthNeverKills)
{
    const CareParams params;
    uint8_t health = 255;
    for (int i = 0; i < 2000; i++)
    {
        const auto next = ConditionHealth(params, AnimalCondition::injured, health, NextHealth(health, 255, 255));
        ASSERT_LE(next, std::max<uint8_t>(health, params.injuryHealthCap));
        health = next;
    }
    EXPECT_EQ(health, params.injuryHealthCap);

    // Below the cap it may recover, but only up to the cap.
    EXPECT_EQ(ConditionHealth(params, AnimalCondition::injured, 60, NextHealth(60, 255, 255)), 61);
    EXPECT_EQ(
        ConditionHealth(params, AnimalCondition::injured, params.injuryHealthCap, NextHealth(params.injuryHealthCap, 255, 255)),
        params.injuryHealthCap);
    // Starvation still hurts an injured animal, but the injury never kills.
    EXPECT_EQ(ConditionHealth(params, AnimalCondition::injured, 1, NextHealth(1, 0, 0)), 0);
    EXPECT_FALSE(DiesOfCondition(AnimalCondition::injured, 0));
    // No condition: M4's rule unchanged.
    EXPECT_EQ(ConditionHealth(params, AnimalCondition::none, 200, 201), 201);
}

TEST(ZooCare, TreatedConditionClearsAndRecovers)
{
    const CareParams params;
    auto record = Healthy();
    record.condition = AnimalCondition::ill;
    record.conditionDays = 3;
    const auto treated = Treat(record);
    EXPECT_EQ(treated.condition, AnimalCondition::none);
    EXPECT_EQ(treated.conditionDays, 0);
    EXPECT_EQ(treated.escapedDays, record.escapedDays);

    // Health then recovers by M4's rule.
    uint8_t health = 40;
    for (int i = 0; i < 10; i++)
        health = ConditionHealth(params, treated.condition, health, NextHealth(health, 255, 255));
    EXPECT_EQ(health, 50);

    // A condition ages a day per pass and no new one starts on top of it.
    auto injured = Healthy();
    injured.condition = AnimalCondition::injured;
    const auto day = AdvanceCareDay(&params, injured, FixedRng(0)); // a draw that would make it ill
    EXPECT_EQ(day.record.condition, AnimalCondition::injured);
    EXPECT_EQ(day.record.conditionDays, 1);
    EXPECT_FALSE(day.fellIll);

    const auto onset = AdvanceCareDay(&params, Healthy(), FixedRng(0));
    EXPECT_TRUE(onset.fellIll);
    EXPECT_EQ(onset.record.condition, AnimalCondition::ill);
    EXPECT_EQ(onset.record.conditionDays, 0);
    const auto hurt = AdvanceCareDay(&params, Healthy(), FixedRng(params.illnessChance));
    EXPECT_TRUE(hurt.gotInjured);
    EXPECT_EQ(hurt.record.condition, AnimalCondition::injured);
}

TEST(ZooCare, EscapeDeadlineBounded)
{
    const CareParams params;
    EXPECT_FALSE(EscapeDeadlineReached(kEscapeDeadlineDays - 1));
    EXPECT_TRUE(EscapeDeadlineReached(kEscapeDeadlineDays));

    auto record = Healthy();
    record.escaped = true;
    const auto rng = FixedRng(kCareChanceScale - 1); // never ill or hurt
    int days = 0;
    while (true)
    {
        const auto day = AdvanceCareDay(&params, record, rng);
        days++;
        record = day.record;
        if (day.removeEscapee)
            break;
        ASSERT_LT(days, 100);
    }
    EXPECT_EQ(days, kEscapeDeadlineDays);
    EXPECT_EQ(record.escapedDays, kEscapeDeadlineDays);

    // A species without care still has the deadline; a housed animal's count resets.
    auto plain = record;
    plain.hasCare = false;
    plain.escapedDays = kEscapeDeadlineDays - 1;
    EXPECT_TRUE(AdvanceCareDay(nullptr, plain, rng).removeEscapee);
    auto home = record;
    home.escaped = false;
    EXPECT_EQ(AdvanceCareDay(&params, home, rng).record.escapedDays, 0);
    EXPECT_FALSE(AdvanceCareDay(&params, home, rng).removeEscapee);
}

// D-2122: a keeper who has darted or is leading an escapee keeps it past the deadline; the animal goes to the
// sanctuary at the first day start it is loose and out of care.
TEST(ZooCare, EscapeeInCareOutlastsDeadline)
{
    const CareParams params;
    const auto rng = FixedRng(kCareChanceScale - 1);
    auto record = Healthy();
    record.escaped = true;
    record.inCare = true;
    record.escapedDays = kEscapeDeadlineDays - 1;
    const auto led = AdvanceCareDay(&params, record, rng);
    EXPECT_FALSE(led.removeEscapee);
    EXPECT_EQ(led.record.escapedDays, kEscapeDeadlineDays);

    auto dropped = led.record;
    dropped.inCare = false;
    EXPECT_TRUE(AdvanceCareDay(&params, dropped, rng).removeEscapee);
}

namespace
{
    struct Trajectory
    {
        uint32_t illnesses{};
        uint32_t injuries{};
        uint32_t deaths{};
        uint32_t treatments{};
        uint32_t longestCondition{};
    };

    // One animal for three game years, its needs met; `vetAfterDays` < 0 means no vet ever comes.
    Trajectory RunThreeYears(uint32_t seed, int vetAfterDays)
    {
        // M11's illness rate, not the shipped one (M12 retuned it, D-2205): this checks the rules, not the balance.
        constexpr uint16_t kM11IllnessChance = 364;
        CareParams params;
        params.illnessChance = kM11IllnessChance;
        const auto rng = SeededRng(seed);
        Trajectory result;
        auto record = Healthy();
        record.inputs.illnessBoost = 8; // enough illness to see in three years
        for (int dayIndex = 0; dayIndex < 735; dayIndex++)
        {
            const auto previous = record.condition;
            const auto day = AdvanceCareDay(&params, record, rng);
            EXPECT_FALSE((day.fellIll || day.gotInjured) && previous != AnimalCondition::none) << "conditions overlap";
            EXPECT_FALSE(day.fellIll && day.gotInjured);
            record = day.record;
            result.illnesses += day.fellIll ? 1 : 0;
            result.injuries += day.gotInjured ? 1 : 0;
            result.longestCondition = std::max<uint32_t>(result.longestCondition, record.conditionDays);
            if (vetAfterDays >= 0 && record.condition != AnimalCondition::none && record.conditionDays >= vetAfterDays)
            {
                record = Treat(record);
                result.treatments++;
            }
            for (int u = 0; u < kNeedsUpdatesPerDay; u++)
            {
                const auto health = record.inputs.health;
                record.inputs.health = ConditionHealth(params, record.condition, health, NextHealth(health, 255, 255));
                if (DiesOfCondition(record.condition, record.inputs.health))
                {
                    EXPECT_EQ(record.condition, AnimalCondition::ill);
                    result.deaths++;
                    record = Healthy(); // a replacement arrives
                    record.inputs.illnessBoost = 8;
                    break;
                }
            }
        }
        return result;
    }
} // namespace

TEST(ZooCare, PureTrajectoryThreeYears)
{
    for (uint32_t seed = 1; seed <= 3; seed++)
    {
        const auto untreated = RunThreeYears(seed, -1);
        EXPECT_GE(untreated.illnesses, 1u) << seed;
        EXPECT_GE(untreated.deaths, 1u) << seed;
        EXPECT_LE(untreated.deaths, untreated.illnesses) << seed;

        const auto treated = RunThreeYears(seed, 2);
        EXPECT_EQ(treated.deaths, 0u) << seed;
        EXPECT_EQ(treated.treatments, treated.illnesses + treated.injuries) << seed;
        EXPECT_LE(treated.longestCondition, 2u) << seed;
        // Deterministic: the same seed gives the same life.
        const auto again = RunThreeYears(seed, 2);
        EXPECT_EQ(again.illnesses, treated.illnesses);
        EXPECT_EQ(again.injuries, treated.injuries);
    }
}
