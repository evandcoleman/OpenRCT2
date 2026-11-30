/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M12 scenario balance (docs/plans/2026-11-17-zoo-m12.md): the acceptance invariants B1-B5 over every scenario, seed
// and strategy (ZooScenarioBalanceLong, run with ZOO_LONG_TESTS=1, D-2210), and the fast static checks behind them.

#include "SaveReloadCheck.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <ctime>
#include <map>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/zoo/awards/ZooAwards.h>
#include <openrct2/zoo/scenario/ScenarioPlayers.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>
#include <set>
#include <string>
#include <tuple>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint32_t kDaysPerGameYear = 245; // March to October
    constexpr uint32_t kRunDays = kDaysPerGameYear * 3;
    constexpr uint32_t kFirstWinDay = 300;
    constexpr uint32_t kMet = 1000; // per mille
    constexpr std::array<uint64_t, 3> kSeeds{ 1, 2, 3 };
    constexpr std::array<PlayerStrategy, 3> kStrategies{ PlayerStrategy::doNothing, PlayerStrategy::medium,
                                                         PlayerStrategy::competent };
    // The five scenarios, in list order (D-2207): three starters, then the two advanced ones (D-2209).
    constexpr std::array<std::string_view, 5> kScenarioIds{ "duckweed-common", "harebell-heights", "slatefall-quarry",
                                                            "fernley", "marshlight" };
    constexpr std::array<std::string_view, 2> kAdvancedIds{ "fernley", "marshlight" };
    // B4: the only scenario the medium strategy wins.
    constexpr std::string_view kMediumWins = "duckweed-common";
    // A5: the scenario whose player keeps four species.
    constexpr std::string_view kVarietyScenario = "harebell-heights";
    // B5: the reload check's park and day, and how long it compares the two runs.
    constexpr std::string_view kReloadScenario = "fernley";
    constexpr uint32_t kReloadDay = 200;
    constexpr uint32_t kReloadTicks = 1200;
    // A runaway guard, not a budget: a 735-day run takes a few seconds (D-2210).
    constexpr double kMaxRunCpuSeconds = 20.0;

    std::string CommittedPath(const StarterScenario& scenario)
    {
        return std::string(ZOO_SOURCE_DATA_DIR) + "/scenarios/" + std::string(scenario.id) + ".park";
    }

    uint32_t DeadlineDay(const StarterScenario& scenario)
    {
        return kDaysPerGameYear * scenario.objective.year;
    }

    std::string_view StrategyName(PlayerStrategy strategy)
    {
        switch (strategy)
        {
            case PlayerStrategy::doNothing:
                return "do-nothing";
            case PlayerStrategy::competent:
                return "competent";
            case PlayerStrategy::medium:
                return "medium";
            case PlayerStrategy::generic:
                return "generic";
        }
        return "?";
    }

    std::string Label(const StarterScenario& scenario, uint64_t seed, PlayerStrategy strategy)
    {
        return std::string(scenario.id) + " seed " + std::to_string(seed) + " " + std::string(StrategyName(strategy));
    }

    bool LongTestsEnabled()
    {
        const char* value = std::getenv("ZOO_LONG_TESTS");
        return value != nullptr && std::string_view(value) == "1";
    }

    uint32_t HousedAnimals(const ZooSimDaySample& sample)
    {
        return sample.animals - sample.unhousedAnimals;
    }

    // Progress on the last sampled day up to `day`; a met objective counts in full even if the animals have moved on.
    uint32_t ProgressOn(const ZooSimResult& result, uint32_t day)
    {
        const ZooSimDaySample* found = nullptr;
        for (const auto& sample : result.daily)
        {
            if (sample.day > day)
                break;
            found = &sample;
        }
        if (found == nullptr)
            return 0;
        if (found->objectiveStatus == "success")
            return kMet;
        return found->objectiveProgress.value_or(0);
    }

    struct BalanceRun
    {
        ZooSimResult result;
        std::string text;
        double cpuSeconds{};
    };
} // namespace

// Fast and pure: what the scenario table and the committed parks promise before anything runs.
class ZooScenarioBalance : public ZooTestFixture
{
};

TEST_F(ZooScenarioBalance, FiveScenariosListed)
{
    const auto scenarios = StarterScenarios();
    ASSERT_EQ(scenarios.size(), kScenarioIds.size());
    std::set<std::string_view> names;
    for (size_t i = 0; i < scenarios.size(); i++)
    {
        const auto& s = scenarios[i];
        EXPECT_EQ(s.id, kScenarioIds[i]);
        EXPECT_FALSE(s.name.empty()) << s.id;
        EXPECT_FALSE(s.details.empty()) << s.id;
        EXPECT_TRUE(names.insert(s.name).second) << s.id << ": name used twice";
        const bool advanced = std::find(kAdvancedIds.begin(), kAdvancedIds.end(), s.id) != kAdvancedIds.end();
        EXPECT_EQ(s.advanced, advanced) << s.id;
    }
}

// The acceptance window opens at day 300, and every gate run ends at day 735.
TEST_F(ZooScenarioBalance, DeadlineAtLeastDay300)
{
    for (const auto& s : StarterScenarios())
    {
        EXPECT_GE(DeadlineDay(s), kFirstWinDay) << s.id;
        EXPECT_LE(DeadlineDay(s), kRunDays) << s.id;
    }
}

namespace
{
    // What the pens a scenario starts with can hold: their capacity in all, and the species in them.
    struct StartingPens
    {
        uint32_t capacity{};
        std::set<std::string> species;
    };

    StartingPens SurveyStartingPens(GameState_t& gameState)
    {
        StartingPens out;
        for (const auto& pen : SurveyPens(gameState))
        {
            out.capacity += pen.capacity;
            out.species.insert(pen.species);
        }
        return out;
    }
} // namespace

// B1's static half: left alone, the pens a scenario starts with cannot meet its target. Breeding stops at a pen's
// capacity (D-1905) and doing nothing buys no animal, builds no pen and adds no species. The beginner scenario is the
// exception by design (D-2201): its medium player wins by filling those same pens, so do-nothing loses it on breeding
// pace alone, which B1 checks in the long suite.
TEST_F(ZooScenarioBalance, DoNothingCannotReachTarget)
{
    for (const auto& s : StarterScenarios())
    {
        if (s.id == kMediumWins)
            continue;
        ASSERT_TRUE(context->LoadParkFromFile(CommittedPath(s), false, true)) << s.id;
        const auto pens = SurveyStartingPens(gameState());
        const auto capacity = pens.capacity;
        const auto& species = pens.species;
        const auto& objective = s.objective;
        switch (objective.kind)
        {
            case ZooObjectiveKind::animalsBy:
            case ZooObjectiveKind::avgWelfareBy:
                EXPECT_GT(objective.target, capacity) << s.id << ": the starting pens hold the target";
                break;
            case ZooObjectiveKind::speciesCount:
                EXPECT_GT(objective.target, species.size()) << s.id << ": the starting pens have the species";
                break;
            case ZooObjectiveKind::birthsBy:
                EXPECT_GT(objective.welfare, capacity) << s.id << ": the starting pens hold the animals asked for";
                break;
            default:
                ADD_FAILURE() << s.id << ": not a zoo objective";
        }
    }
}

// B4's static half: the beginner's starting pens hold its target, so restocking them alone can win it.
TEST_F(ZooScenarioBalance, MediumCanFillTheBeginnerTarget)
{
    const auto* beginner = FindStarterScenario(kMediumWins);
    ASSERT_NE(beginner, nullptr);
    ASSERT_EQ(beginner->objective.kind, ZooObjectiveKind::animalsBy);
    ASSERT_TRUE(context->LoadParkFromFile(CommittedPath(*beginner), false, true));
    EXPECT_GE(SurveyStartingPens(gameState()).capacity, beginner->objective.target);
}

// The gate (D-2210): every scenario, seed and strategy played 735 days with early completion, each run once per
// process. Skipped unless ZOO_LONG_TESTS=1, so Zoo* stays fast.
class ZooScenarioBalanceLong : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        if (!LongTestsEnabled())
            GTEST_SKIP() << "the M12 balance gate runs with ZOO_LONG_TESTS=1";
        ZooTestFixture::SetUp();
    }

    void TearDown() override
    {
        if (context)
            ZooTestFixture::TearDown();
    }

    const BalanceRun& balanceRun(const StarterScenario& s, uint64_t seed, PlayerStrategy strategy)
    {
        static std::map<std::tuple<std::string, uint64_t, PlayerStrategy>, std::unique_ptr<BalanceRun>> runs;
        const auto key = std::make_tuple(std::string(s.id), seed, strategy);
        if (const auto it = runs.find(key); it != runs.end())
            return *it->second;
        return *runs.emplace(key, freshRun(s, seed, strategy, kRunDays)).first->second;
    }

    std::unique_ptr<BalanceRun> freshRun(const StarterScenario& s, uint64_t seed, PlayerStrategy strategy, uint32_t days)
    {
        const auto label = Label(s, seed, strategy);
        ZooSimConfig config;
        config.source = CommittedPath(s);
        config.asScenario = true;
        config.days = days;
        config.seed = seed;
        config.check = true;
        config.playerLookup = FindStarterScenarioPlayer;
        config.overrides = { { "player", std::to_string(static_cast<int>(strategy)) }, { "earlyCompletion", "1" } };

        auto run = std::make_unique<BalanceRun>();
        const auto start = std::clock();
        run->result = RunZooSim(*context, config);
        run->cpuSeconds = static_cast<double>(std::clock() - start) / CLOCKS_PER_SEC;
        EXPECT_TRUE(run->result.success) << label << ": " << run->result.error;
        if (run->result.success)
            run->text = ZooSimStatsToString(run->result);
        EXPECT_LE(run->cpuSeconds, kMaxRunCpuSeconds) << label;
        RecordProperty(label + " cpuSeconds", std::to_string(run->cpuSeconds));
        return run;
    }

    // Runs `check` on every scenario and seed for `strategy`, labelled.
    template<typename Check>
    void forEachRun(PlayerStrategy strategy, Check check)
    {
        for (const auto& s : StarterScenarios())
        {
            for (const auto seed : kSeeds)
            {
                const auto& run = balanceRun(s, seed, strategy);
                if (run.result.success)
                    check(s, run.result, Label(s, seed, strategy));
            }
        }
    }
};

// B1: left alone, every scenario is lost, and is never won on the way.
TEST_F(ZooScenarioBalanceLong, DoNothingLoses)
{
    forEachRun(PlayerStrategy::doNothing, [](const StarterScenario&, const ZooSimResult& result, const std::string& label) {
        EXPECT_EQ(result.final.objective.status, "failure") << label;
        for (const auto& sample : result.daily)
            ASSERT_NE(sample.objectiveStatus, "success") << label << " day " << sample.day;
    });
}

// B2: the competent player wins each scenario between day 300 and its deadline, with no animal outside its pen.
TEST_F(ZooScenarioBalanceLong, CompetentWinsInTheWindow)
{
    forEachRun(PlayerStrategy::competent, [](const StarterScenario& s, const ZooSimResult& result, const std::string& label) {
        EXPECT_EQ(result.final.objective.status, "success") << label;
        const auto day = result.final.objective.completedDay;
        ASSERT_TRUE(day.has_value()) << label;
        EXPECT_GE(*day, kFirstWinDay) << label;
        EXPECT_LE(*day, DeadlineDay(s)) << label;
        EXPECT_EQ(result.violationCount, 0u) << label << ": " << (result.violations.empty() ? "" : result.violations[0]);
        RecordProperty(label + " completedDay", static_cast<int>(*day));
    });
}

// M11 (D-2114), moved here by M12: the competent player still meets a count objective on the deadline day, as the
// game judges it without early completion, and loses no animal to illness. A welfare mean drifts a few points from day
// to day as food, dung and elders come and go, so welfare objectives are judged by B2 alone (D-2211).
TEST_F(ZooScenarioBalanceLong, CompetentHoldsTheObjectiveAtTheDeadline)
{
    forEachRun(PlayerStrategy::competent, [](const StarterScenario& s, const ZooSimResult& result, const std::string& label) {
        EXPECT_EQ(result.final.care.illnessDeaths, 0u) << label;
        if (s.objective.kind == ZooObjectiveKind::avgWelfareBy)
            return;
        const auto deadline = DeadlineDay(s);
        const auto it = std::find_if(
            result.daily.begin(), result.daily.end(), [deadline](const ZooSimDaySample& d) { return d.day == deadline; });
        ASSERT_NE(it, result.daily.end()) << label;
        EXPECT_EQ(it->objectiveProgress.value_or(0), kMet) << label;
    });
}

// A5 (M7), moved here by M12: Harebell Heights' player earns best animal variety once it keeps four species.
TEST_F(ZooScenarioBalanceLong, CompetentEarnsAnimalVariety)
{
    const auto* harebell = FindStarterScenario(kVarietyScenario);
    ASSERT_NE(harebell, nullptr);
    for (const auto seed : kSeeds)
    {
        const auto& result = balanceRun(*harebell, seed, PlayerStrategy::competent).result;
        const bool variety = std::any_of(result.daily.begin(), result.daily.end(), [](const ZooSimDaySample& d) {
            return std::find(d.awards.begin(), d.awards.end(), static_cast<uint16_t>(ZooAwardId::kBestAnimalVariety))
                != d.awards.end();
        });
        EXPECT_TRUE(variety) << Label(*harebell, seed, PlayerStrategy::competent);
    }
}

// B3: no zoo is empty at the end of year 3: played competently or medium anywhere, or left alone in a starter.
TEST_F(ZooScenarioBalanceLong, NoEmptyZooAtYearThree)
{
    for (const auto strategy : kStrategies)
    {
        forEachRun(strategy, [strategy](const StarterScenario& s, const ZooSimResult& result, const std::string& label) {
            if (strategy == PlayerStrategy::doNothing && s.advanced)
                return;
            ASSERT_FALSE(result.daily.empty()) << label;
            EXPECT_EQ(result.daily.back().day, kRunDays) << label;
            EXPECT_GT(HousedAnimals(result.daily.back()), 0u) << label;
        });
    }
}

// B4: at the deadline the competent player is ahead of both others wherever they fail, and medium wins only the
// beginner scenario. D-2201: medium may trail do-nothing (restocking to capacity stops breeding, D-1905) and ties it
// where neither can add a species, so the two are not ordered.
TEST_F(ZooScenarioBalanceLong, DifficultyCurve)
{
    for (const auto& s : StarterScenarios())
    {
        const auto deadline = DeadlineDay(s);
        for (const auto seed : kSeeds)
        {
            const auto& doNothing = balanceRun(s, seed, PlayerStrategy::doNothing).result;
            const auto& medium = balanceRun(s, seed, PlayerStrategy::medium).result;
            const auto& competent = balanceRun(s, seed, PlayerStrategy::competent).result;
            if (!doNothing.success || !medium.success || !competent.success)
                continue;
            const auto label = std::string(s.id) + " seed " + std::to_string(seed);
            const auto dn = ProgressOn(doNothing, deadline);
            const auto med = ProgressOn(medium, deadline);
            const auto comp = ProgressOn(competent, deadline);
            RecordProperty(label + " progress", std::to_string(dn) + "/" + std::to_string(med) + "/" + std::to_string(comp));
            EXPECT_LT(dn, comp) << label;
            EXPECT_LE(med, comp) << label;
            const bool mediumShouldWin = s.id == kMediumWins;
            EXPECT_EQ(medium.final.objective.status, mediumShouldWin ? "success" : "failure") << label;
            if (!mediumShouldWin)
                EXPECT_LT(med, comp) << label;
        }
    }
}

// B5: the same seed gives byte-identical stats, and a save and reload mid-run continues identically.
TEST_F(ZooScenarioBalanceLong, DeterministicAndSurvivesReload)
{
    const auto* fernley = FindStarterScenario(kReloadScenario);
    ASSERT_NE(fernley, nullptr);
    for (const auto strategy : kStrategies)
    {
        const auto again = freshRun(*fernley, 1, strategy, kRunDays);
        EXPECT_EQ(again->text, balanceRun(*fernley, 1, strategy).text) << Label(*fernley, 1, strategy);
    }

    const auto upToReload = freshRun(*fernley, 1, PlayerStrategy::competent, kReloadDay);
    ASSERT_TRUE(upToReload->result.success);
    ExpectReloadMatchesUnbroken(*context, kReloadTicks);
}
