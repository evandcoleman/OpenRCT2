/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The harness's scripted player and scenario options (D-1711).

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/config/Config.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/scenario/ScenarioPlayers.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>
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
    constexpr uint32_t kStarterDays = 30;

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

    // A committed starter scenario, loaded as a scenario, with the starter players on offer.
    ZooSimResult runStarter(const StarterScenario& scenario, std::vector<std::pair<std::string, std::string>> overrides)
    {
        ZooSimConfig config;
        config.source = std::string(ZOO_SOURCE_DATA_DIR) + "/scenarios/" + std::string(scenario.id) + ".park";
        config.asScenario = true;
        config.days = kStarterDays;
        config.seed = 1;
        config.playerLookup = FindStarterScenarioPlayer;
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

// M12: a repeating step plays on every day it is ready and holds the steps after it back for good.
TEST_F(ZooSimPlayer, ARepeatingStepPlaysEveryReadyDay)
{
    auto repeating = step("again");
    repeating.repeats = true;
    const auto result = run({ step("first"), repeating, step("never") });
    ASSERT_TRUE(result.success) << result.error;
    std::vector<std::string> expected{ "first" };
    expected.insert(expected.end(), kDays, "again");
    EXPECT_EQ(played, expected);
    EXPECT_EQ(result.playerSteps.size(), 1u + kDays);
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

    config.playerLookup = [this](const GameState_t&, PlayerStrategy) { return std::optional(ScenarioPlayer{ step("found") }); };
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

// M12 (D-2202): `player=0` is the do-nothing strategy: no steps, the same run as asking for no player.
TEST_F(ZooSimPlayer, DoNothingIssuesNoActions)
{
    const auto& scenario = StarterScenarios().front();
    const auto doNothing = runStarter(scenario, { { "player", "0" } });
    ASSERT_TRUE(doNothing.success) << doNothing.error;
    EXPECT_TRUE(doNothing.playerSteps.empty());
    const auto noPlayer = runStarter(scenario, {});
    ASSERT_TRUE(noPlayer.success) << noPlayer.error;
    EXPECT_EQ(ZooSimStatsToString(doNothing), ZooSimStatsToString(noPlayer));
    ASSERT_TRUE(doNothing.final.objective.progress.has_value());
    ASSERT_FALSE(doNothing.daily.empty());
    EXPECT_EQ(doNothing.daily.back().objectiveProgress, doNothing.final.objective.progress) << "undecided: the same facts";
}

// M12 (D-2202): the medium strategy hires a vet and keeps the pens it starts with full while it has the cash, and does
// nothing else: no new pen, no research change.
TEST_F(ZooSimPlayer, MediumRestocksExistingPensOnly)
{
    const auto& scenario = StarterScenarios().front();
    const auto doNothing = runStarter(scenario, {});
    ASSERT_TRUE(doNothing.success) << doNothing.error;
    const auto medium = runStarter(scenario, { { "player", "2" } });
    ASSERT_TRUE(medium.success) << medium.error;

    ASSERT_FALSE(medium.playerSteps.empty());
    EXPECT_EQ(medium.playerSteps.front().name, "hire a vet");
    const auto vets = std::count_if(
        medium.final.staff.begin(), medium.final.staff.end(), [](const ZooSimStaffRow& s) { return s.type == "vet"; });
    EXPECT_EQ(vets, 1);
    EXPECT_EQ(medium.final.staff.size(), doNothing.final.staff.size() + 1) << "a vet and nothing else";
    ASSERT_EQ(medium.final.enclosures.size(), doNothing.final.enclosures.size()) << "no new pen";
    bool restocked = false;
    for (size_t i = 0; i < medium.final.enclosures.size(); i++)
    {
        const auto& pen = medium.final.enclosures[i];
        EXPECT_LE(pen.animals, pen.capacity) << "pen " << pen.id;
        restocked = restocked || pen.animals > doNothing.final.enclosures[i].animals;
    }
    EXPECT_TRUE(restocked);
    EXPECT_EQ(gameState().researchFundingLevel, scenario.researchFunding);
    EXPECT_EQ(medium.final.research.inventedAnimals, doNothing.final.research.inventedAnimals);
}

// S1 (M32): stopWhenObjectiveMet ends the run on the day the objective is decided and reports the same day a full run does.
TEST_F(ZooSimPlayer, StopWhenObjectiveMetEndsOnTheCompletedDay)
{
    constexpr uint32_t kRunDays = 6;
    constexpr uint32_t kDecidedAfterTick = 3 * 40;
    const auto play = [&](bool stopEarly) {
        const auto& scenario = StarterScenarios().front();
        ZooSimConfig config;
        config.source = std::string(ZOO_SOURCE_DATA_DIR) + "/scenarios/" + std::string(scenario.id) + ".park";
        config.asScenario = true;
        config.days = kRunDays;
        config.seed = 1;
        config.overrides = { { "earlyCompletion", "1" } };
        config.stopWhenObjectiveMet = stopEarly;
        uint32_t ticks = 0;
        // The untouched scenario fails at its deadline: move the date there so the objective is decided mid-run.
        config.traceSink = [&](GameState_t& gs) {
            if (++ticks == kDecidedAfterTick)
                gs.date = Date{ static_cast<uint32_t>(MONTH_COUNT * scenario.objective.year), 0 };
        };
        return RunZooSim(*context, config);
    };
    const auto full = play(false);
    ASSERT_TRUE(full.success) << full.error;
    ASSERT_TRUE(full.final.objective.completedDay.has_value());
    const auto stopped = play(true);
    ASSERT_TRUE(stopped.success) << stopped.error;
    EXPECT_EQ(stopped.final.objective.completedDay, full.final.objective.completedDay);
    ASSERT_FALSE(stopped.daily.empty());
    EXPECT_EQ(stopped.daily.back().day, *stopped.final.objective.completedDay);
    EXPECT_LT(stopped.daily.size(), full.daily.size());
    EXPECT_EQ(full.daily.size(), kRunDays);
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

// M12 (D-2209): what a breeder sells from a pen too full for another litter (D-1905). It keeps a breeding pair (the
// oldest adult male and the oldest hen ready to breed) and every pregnant hen, and sells the youngest of the rest.
class ZooSurplusAnimal : public ZooTestFixture
{
protected:
    static constexpr std::string_view kFlamingo = "zoo.animal.flamingo";
    static constexpr uint32_t kFlamingoPenCapacity = 5; // 16 tiles at 3 a bird
    static constexpr uint16_t kLifespan = 900;

    struct Bird
    {
        AnimalSex sex;
        uint16_t ageDays;
        uint8_t litter{};
        uint16_t cooldownDays{};
    };

    // Ids of `birds` in the order given.
    std::vector<EntityId> flock;

    // A 4x4 flamingo pen of well-kept `birds`.
    StockedPen buildPen(const std::vector<Bird>& birds)
    {
        seed();
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll().fenceRect({ 4, 4 }, { 7, 7 });
        for (size_t i = 0; i < birds.size(); i++)
            builder.animal({ 4 + static_cast<int32_t>(i % 4), 4 + static_cast<int32_t>(i / 4) }, kFlamingo, birds[i].sex);
        const auto result = builder.openPark().finish();
        EXPECT_TRUE(result.success) << result.error;

        std::vector<Animal*> animals;
        for (auto* animal : EntityList<Animal>())
            animals.push_back(animal);
        std::sort(animals.begin(), animals.end(), [](const Animal* a, const Animal* b) {
            return a->id.ToUnderlying() < b->id.ToUnderlying();
        });
        EXPECT_EQ(animals.size(), birds.size());
        for (size_t i = 0; i < animals.size() && i < birds.size(); i++)
        {
            auto& animal = *animals[i];
            animal.sex = birds[i].sex;
            animal.lifespanDays = kLifespan;
            animal.ageDays = birds[i].ageDays;
            animal.litter = birds[i].litter;
            animal.breedCooldownDays = birds[i].cooldownDays;
            animal.welfare = 255;
            flock.push_back(animal.id);
        }
        const auto pens = SurveyPens(gameState());
        EXPECT_EQ(pens.size(), 1u);
        if (pens.empty())
            return {};
        EXPECT_EQ(pens.front().capacity, kFlamingoPenCapacity);
        return pens.front();
    }
};

TEST_F(ZooSurplusAnimal, SellsTheYoungestSpareBirdOfAFullPen)
{
    const auto pen = buildPen({
        { AnimalSex::female, 400 }, // the breeding hen
        { AnimalSex::female, 30 },  // a chick: the youngest
        { AnimalSex::male, 380 },   // the breeding male
        { AnimalSex::female, 370 },
        { AnimalSex::male, 360 },
    });
    EXPECT_EQ(SurplusAnimal(gameState(), pen), flock[1]);
}

TEST_F(ZooSurplusAnimal, KeepsTheBreedingPairWhenTheyAreTheYoungest)
{
    const auto pen = buildPen({
        { AnimalSex::female, 400, 0, 50 }, // resting
        { AnimalSex::female, 390, 0, 50 },
        { AnimalSex::male, 160 },   // the only male: the breeding male
        { AnimalSex::female, 200 }, // the only hen ready: the breeding hen
        { AnimalSex::female, 380, 0, 50 },
    });
    EXPECT_EQ(SurplusAnimal(gameState(), pen), flock[4]);
}

TEST_F(ZooSurplusAnimal, KeepsEveryBirdWhileThePenHasRoom)
{
    const auto pen = buildPen({
        { AnimalSex::female, 400 },
        { AnimalSex::female, 30 },
        { AnimalSex::male, 380 },
        { AnimalSex::female, 370 },
    });
    EXPECT_EQ(SurplusAnimal(gameState(), pen), std::nullopt);
}

TEST_F(ZooSurplusAnimal, KeepsEveryBirdWhenNoHenIsReadyToBreed)
{
    const auto pen = buildPen({
        { AnimalSex::female, 400, 1 }, // her chick takes the last place
        { AnimalSex::female, 30 },
        { AnimalSex::male, 380 },
        { AnimalSex::female, 370, 0, 50 },
    });
    EXPECT_EQ(SurplusAnimal(gameState(), pen), std::nullopt);
}
