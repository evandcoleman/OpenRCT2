/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTestFixture.h"

#include <algorithm>
#include <filesystem>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/park/ParkSetEntranceFeeAction.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    class RecordingModule final : public Sim::ISimModule
    {
    public:
        RecordingModule(std::string id, std::vector<std::string>& log)
            : _id(std::move(id))
            , _log(log)
        {
        }

        std::string_view id() const override
        {
            return _id;
        }
        void onTick(GameState_t&) override
        {
            _log.push_back(_id + ":tick");
        }
        void onReset(GameState_t&) override
        {
            _log.push_back(_id + ":reset");
        }
        void onPostLoad(GameState_t&) override
        {
            _log.push_back(_id + ":load");
        }

    private:
        std::string _id;
        std::vector<std::string>& _log;
    };

    struct CounterState final : Sim::IModuleState
    {
        int32_t value{};
    };

    // Runs actions as the game loop would, so they execute instead of being queued.
    class ScopedInUpdate
    {
    public:
        ScopedInUpdate()
        {
            gInUpdateCode = true;
        }
        ~ScopedInUpdate()
        {
            gInUpdateCode = false;
        }
    };
} // namespace

class ZooSimModule : public ZooTestFixture
{
protected:
    std::vector<std::string> log;

    void SetUp() override
    {
        ZooTestFixture::SetUp();
        auto result = Zoo::ScriptedParkBuilder(gameState(), *context).map(16, 16).finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    void addRecorders()
    {
        context->GetSimModules().add(std::make_unique<RecordingModule>("a", log));
        context->GetSimModules().add(std::make_unique<RecordingModule>("b", log));
    }
};

TEST_F(ZooSimModule, DefaultContextRegistersZooModule)
{
    EXPECT_NE(context->GetSimModules().find(Zoo::ZooModule::kId), nullptr);
}

TEST_F(ZooSimModule, TickCalledOncePerGameTickInRegistrationOrder)
{
    addRecorders();

    tick(3);

    std::vector<std::string> expected = { "a:tick", "b:tick", "a:tick", "b:tick", "a:tick", "b:tick" };
    EXPECT_EQ(log, expected);
}

TEST_F(ZooSimModule, StateResetOnNewGame)
{
    addRecorders();
    gameState().modules.getOrCreate<CounterState>().value = 7;

    gameStateInitAll(gameState(), { 16, 16 });

    EXPECT_EQ(gameState().modules.find<CounterState>(), nullptr);
    std::vector<std::string> expected = { "a:reset", "b:reset" };
    EXPECT_EQ(log, expected);
}

TEST_F(ZooSimModule, PostLoadCalledAfterParkLoad)
{
    const auto path = (std::filesystem::temp_directory_path() / "zoo-sim-module-postload.park").string();
    ASSERT_TRUE(ScenarioSave(gameState(), path, {}));
    addRecorders();

    ASSERT_TRUE(context->LoadParkFromFile(path));
    std::filesystem::remove(path);

    ASSERT_FALSE(log.empty());
    EXPECT_EQ(log.back(), "b:load");
    EXPECT_EQ(std::count(log.begin(), log.end(), "a:load"), 1);
}

TEST_F(ZooSimModule, ExecuteListenerFiresOnlyOnSuccess)
{
    std::vector<GameCommand> seen;
    GameActions::ExecuteListenerSubscription subscription(
        [&](GameState_t&, const GameActions::GameAction& action, const GameActions::Result& result) {
            EXPECT_EQ(result.error, GameActions::Status::ok);
            seen.push_back(action.GetType());
        });

    ScopedInUpdate inUpdate;
    const GameActions::ParkSetEntranceFeeAction valid(5.00_GBP);
    const GameActions::ParkSetEntranceFeeAction invalid(-1);
    auto ok = GameActions::Execute(&valid, gameState());
    auto bad = GameActions::Execute(&invalid, gameState());

    ASSERT_EQ(ok.error, GameActions::Status::ok);
    ASSERT_NE(bad.error, GameActions::Status::ok);
    EXPECT_EQ(seen, std::vector<GameCommand>{ GameCommand::setParkEntranceFee });
}

TEST_F(ZooSimModule, ExecuteListenerStopsWhenSubscriptionEnds)
{
    int32_t calls = 0;
    {
        GameActions::ExecuteListenerSubscription subscription(
            [&](GameState_t&, const GameActions::GameAction&, const GameActions::Result&) { calls++; });
        ScopedInUpdate inUpdate;
        const GameActions::ParkSetEntranceFeeAction first(1.00_GBP);
        GameActions::Execute(&first, gameState());
    }
    ScopedInUpdate inUpdate;
    const GameActions::ParkSetEntranceFeeAction second(2.00_GBP);
    GameActions::Execute(&second, gameState());

    EXPECT_EQ(calls, 1);
}

TEST_F(ZooSimModule, GhostActionsDoNotDirtyEnclosures)
{
    // Build-tool hover previews execute ghost actions every tick; they never change a fence.
    auto& zoo = Zoo::GetZooState(gameState());
    zoo.enclosuresDirty = false;
    ScopedInUpdate inUpdate;

    GameActions::ParkSetEntranceFeeAction ghost(5.00_GBP);
    ghost.SetFlags({ GameActions::CommandFlag::ghost });
    ASSERT_EQ(GameActions::Execute(&ghost, gameState()).error, GameActions::Status::ok);
    EXPECT_FALSE(zoo.enclosuresDirty);

    const GameActions::ParkSetEntranceFeeAction real(5.00_GBP);
    ASSERT_EQ(GameActions::Execute(&real, gameState()).error, GameActions::Status::ok);
    EXPECT_TRUE(zoo.enclosuresDirty);
}

namespace
{
    // Offers fixed (id, draw) candidates and records goals; viewing is never asked here.
    class FakeChoiceProvider final : public Sim::IAttractionProvider
    {
    public:
        explicit FakeChoiceProvider(
            std::vector<std::pair<uint16_t, int32_t>> offers, Sim::AttractionKind kind = Sim::AttractionKind::enclosure)
            : _offers(std::move(offers))
            , _kind(kind)
        {
        }

        std::optional<Sim::AttractionRef> findViewable(const GameState_t&, const TileCoordsXYZ&, Direction) const override
        {
            return std::nullopt;
        }
        int16_t viewSatisfaction(const GameState_t&, Sim::AttractionRef, const Guest&) const override
        {
            return 0;
        }
        void onViewed(GameState_t&, Sim::AttractionRef, Guest&, int16_t) override
        {
        }
        void appendCandidates(const GameState_t&, Guest&, std::vector<Sim::AttractionCandidate>& out) const override
        {
            for (const auto& [id, draw] : _offers)
                out.push_back({ nullptr, { _kind, id }, draw, TileCoordsXYZ{ id, 1, 2 }, 1 });
        }
        std::optional<Sim::AttractionGoal> goalOf(const GameState_t&, const Guest&) const override
        {
            return goal;
        }

        std::optional<Sim::AttractionGoal> goal;

    private:
        std::vector<std::pair<uint16_t, int32_t>> _offers;
        Sim::AttractionKind _kind;
    };
} // namespace

class ZooSeamChoice : public ZooTestFixture
{
protected:
    Sim::AttractionRegistry registry;
    Guest guest;

    std::optional<Sim::AttractionCandidate> pick()
    {
        return registry.pickBest(gameState(), guest);
    }
};

TEST_F(ZooSeamChoice, HighestDrawWins)
{
    FakeChoiceProvider low({ { 1, 100 }, { 2, 300 } });
    FakeChoiceProvider high({ { 3, 250 } });
    registry.add(low);
    registry.add(high);

    const auto best = pick();

    ASSERT_TRUE(best.has_value());
    EXPECT_EQ(best->provider, &low);
    EXPECT_EQ(best->ref.id, 2);
    EXPECT_EQ(best->draw, 300);
    EXPECT_EQ(best->goalTile, (TileCoordsXYZ{ 2, 1, 2 }));
}

TEST_F(ZooSeamChoice, TiesGoToRegistrationOrderThenLowerId)
{
    FakeChoiceProvider first({ { 9, 200 }, { 4, 200 } });
    FakeChoiceProvider second({ { 1, 200 } });
    registry.add(first);
    registry.add(second);

    const auto best = pick();

    ASSERT_TRUE(best.has_value());
    EXPECT_EQ(best->provider, &first);
    EXPECT_EQ(best->ref.id, 4);
}

// zoo-sim --set goals=0: guests choose among rides only, and see pens by chance as in M5.
TEST_F(ZooSeamChoice, ViewGoalsOffLeavesOnlyRides)
{
    FakeChoiceProvider rides({ { 5, 100 } }, Sim::AttractionKind::ride);
    FakeChoiceProvider pens({ { 1, 900 } });
    registry.add(rides);
    registry.add(pens);

    registry.setViewGoalsEnabled(false);
    const auto ridesOnly = pick();
    registry.setViewGoalsEnabled(true);
    const auto withPens = pick();

    ASSERT_TRUE(ridesOnly.has_value());
    EXPECT_EQ(ridesOnly->provider, &rides);
    ASSERT_TRUE(withPens.has_value());
    EXPECT_EQ(withPens->provider, &pens);
}

TEST_F(ZooSeamChoice, NoCandidatesPicksNothing)
{
    FakeChoiceProvider none({});
    registry.add(none);

    EXPECT_FALSE(pick().has_value());
    EXPECT_FALSE(Sim::AttractionRegistry{}.pickBest(gameState(), guest).has_value());
}

TEST_F(ZooSeamChoice, NonPositiveDrawsAreIgnored)
{
    FakeChoiceProvider dull({ { 1, 0 }, { 2, -40 } });
    registry.add(dull);
    EXPECT_FALSE(pick().has_value());

    FakeChoiceProvider faint({ { 3, 1 } });
    registry.add(faint);
    const auto best = pick();
    ASSERT_TRUE(best.has_value());
    EXPECT_EQ(best->ref.id, 3);
}

TEST_F(ZooSeamChoice, PickingDrawsNoRandomNumbers)
{
    FakeChoiceProvider a({ { 1, 10 }, { 2, 10 } });
    FakeChoiceProvider b({ { 3, 10 } });
    registry.add(a);
    registry.add(b);
    seed();
    const auto before = ScenarioRandState();

    (void)pick();
    (void)registry.goalOf(gameState(), guest);

    EXPECT_EQ(ScenarioRandState().s0, before.s0);
    EXPECT_EQ(ScenarioRandState().s1, before.s1);
}

TEST_F(ZooSeamChoice, GoalOfReturnsFirstProvidersGoal)
{
    FakeChoiceProvider a({});
    FakeChoiceProvider b({});
    FakeChoiceProvider c({});
    registry.add(a);
    registry.add(b);
    registry.add(c);
    EXPECT_FALSE(registry.goalOf(gameState(), guest).has_value());

    const Sim::AttractionGoal second{ { Sim::AttractionKind::enclosure, 7 }, { 1, 2, 3 }, 2, 40 };
    const Sim::AttractionGoal third{ { Sim::AttractionKind::enclosure, 8 }, { 4, 5, 6 }, 3, 50 };
    b.goal = second;
    c.goal = third;

    EXPECT_EQ(registry.goalOf(gameState(), guest), second);
}
