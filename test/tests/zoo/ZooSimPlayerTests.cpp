/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The harness's scripted player and scenario options (D-1711).

#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/config/Config.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kSource = "scripted:m1-capybara";
    constexpr uint32_t kDays = 4;
    constexpr int32_t kLateDay = 2; // Date::GetDay counts from 0

    bool fromDay(const GameState_t& gameState, int32_t day)
    {
        return gameState.date.GetDay() >= day;
    }

    size_t countStaff()
    {
        size_t count = 0;
        for ([[maybe_unused]] auto* staff : EntityList<Staff>())
            count++;
        return count;
    }
} // namespace

class ZooSimPlayer : public ZooTestFixture
{
protected:
    std::vector<std::string> played;

    PlayerStep step(std::string name, std::function<bool(const GameState_t&)> ready = nullptr)
    {
        return PlayerStep{ name, std::move(ready), [this, name](ScriptedParkBuilder&) { played.push_back(name); } };
    }

    ZooSimResult run(ScenarioPlayer player, std::vector<std::pair<std::string, std::string>> overrides = {})
    {
        ZooSimConfig config;
        config.source = kSource;
        config.days = kDays;
        config.player = std::move(player);
        config.overrides = std::move(overrides);
        return RunZooSim(*context, config);
    }
};

TEST_F(ZooSimPlayer, StepsPlayOnceAndInOrder)
{
    const auto result = run({ step("first"), step("second"), step("late", [](const auto& gs) { return fromDay(gs, kLateDay); }) });
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_EQ(played, (std::vector<std::string>{ "first", "second", "late" }));
    ASSERT_EQ(result.playerSteps.size(), 3u);
    EXPECT_EQ(result.playerSteps[0].day, 1u) << "ready steps play before the first day";
    EXPECT_EQ(result.playerSteps[1].day, 1u);
    EXPECT_GT(result.playerSteps[2].day, 1u);
}

TEST_F(ZooSimPlayer, AStepWaitsForReadyAndHoldsBackLaterSteps)
{
    const auto result = run({ step("gate", [](const auto&) { return false; }), step("after") });
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_TRUE(played.empty());
    EXPECT_TRUE(result.playerSteps.empty());
}

TEST_F(ZooSimPlayer, AFailedActionEndsTheRunNamingItsStep)
{
    const auto result = run({ step("fine"), PlayerStep{ "reset the map", nullptr, [](ScriptedParkBuilder& builder) {
                                                           builder.map(16, 16);
                                                       } } });
    EXPECT_FALSE(result.success);
    EXPECT_NE(result.error.find("player step 'reset the map'"), std::string::npos) << result.error;
    EXPECT_NE(result.error.find("attached"), std::string::npos) << result.error;
}

TEST_F(ZooSimPlayer, StepsPlayInTheRunningParkAsAPlayer)
{
    size_t staffBefore = 0;
    money64 cashBefore = 0;
    bool inEditor = true;
    const auto result = run({ PlayerStep{ "hire", nullptr, [&](ScriptedParkBuilder& builder) {
                                             inEditor = isInEditorMode();
                                             staffBefore = countStaff();
                                             cashBefore = gameState().park.cash;
                                             builder.zookeeper();
                                         } } });
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_FALSE(inEditor);
    EXPECT_EQ(result.final.staff.size(), staffBefore + 1);
    EXPECT_GT(cashBefore, 0);
}

TEST_F(ZooSimPlayer, OutputIsDeterministic)
{
    const auto player = [this] {
        return ScenarioPlayer{ PlayerStep{ "hire", nullptr, [](ScriptedParkBuilder& builder) { builder.zookeeper(); } },
                               step("late", [](const auto& gs) { return fromDay(gs, kLateDay); }) };
    };
    const auto first = ZooSimStatsToString(run(player()));
    const auto second = ZooSimStatsToString(run(player()));
    EXPECT_EQ(first, second);
    EXPECT_NE(first.find("\"player\""), std::string::npos);
    EXPECT_NE(first.find("\"objectiveStatus\""), std::string::npos);
}

TEST_F(ZooSimPlayer, PlayerOptionAsksTheParkForItsPlayer)
{
    ZooSimConfig config;
    config.source = kSource;
    config.days = 1;
    config.overrides = { { "player", "1" } };
    const auto missing = RunZooSim(*context, config);
    EXPECT_FALSE(missing.success);
    EXPECT_NE(missing.error.find("no scripted player"), std::string::npos) << missing.error;

    config.playerLookup = [this](const GameState_t&) { return std::optional(ScenarioPlayer{ step("found") }); };
    const auto found = RunZooSim(*context, config);
    ASSERT_TRUE(found.success) << found.error;
    EXPECT_EQ(played, std::vector<std::string>{ "found" });
}

TEST_F(ZooSimPlayer, EarlyCompletionOptionIsRestoredAfterTheRun)
{
    auto& allowEarly = Config::Get().general.allowEarlyCompletion;
    const auto saved = allowEarly;
    allowEarly = false;
    bool duringRun = false;
    const auto result = run(
        { PlayerStep{ "look", nullptr, [&](ScriptedParkBuilder&) { duringRun = Config::Get().general.allowEarlyCompletion; } } },
        { { "earlyCompletion", "1" } });
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_TRUE(duringRun);
    EXPECT_FALSE(allowEarly);
    allowEarly = saved;
}

TEST_F(ZooSimPlayer, ScenarioLoadingIsForParkFiles)
{
    ZooSimConfig config;
    config.source = kSource;
    config.days = 1;
    config.asScenario = true;
    const auto result = RunZooSim(*context, config);
    EXPECT_FALSE(result.success);
    EXPECT_NE(result.error.find("--scenario"), std::string::npos) << result.error;
}

TEST_F(ZooSimPlayer, StatsReportObjectiveAwardsAndResearch)
{
    const auto result = run({});
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_EQ(result.final.objective.status, "undecided");
    EXPECT_FALSE(result.final.objective.completedDay.has_value());
    EXPECT_FALSE(result.final.research.inventedAnimals.empty()) << "no animal research: every species counts as invented";
    EXPECT_TRUE(result.final.research.uninventedAnimals.empty());
    ASSERT_FALSE(result.daily.empty());
    EXPECT_EQ(result.daily.back().objectiveStatus, "undecided");
}
