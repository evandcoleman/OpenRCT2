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
