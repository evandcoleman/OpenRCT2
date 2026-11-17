/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// PLAN M8 step 7 (D-1810): zoo state survives a multiplayer map transfer, and zoo actions replay without a checksum
// fault. The transfer goes through the same save and load functions the server and client use
// (park/NetworkPark), then the server's line and the client's line are ticked and compared tick by tick.

#include "ZooTestFixture.h"

#include <array>
#include <cstring>
#include <filesystem>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/ReplayManager.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/core/OrcaStream.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/park/NetworkPark.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalRemoveAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/park/ZooParkChunk.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kScenario = "scripted:m6-choice";
    constexpr std::array<uint64_t, 3> kSeeds{ 1, 2, 3 };
    constexpr uint32_t kLineTicks = 2000;
    constexpr uint32_t kMaxWarmupDays = 30;
    constexpr uint32_t kReplayDays = 5;
    // BuildMultiPenPark's pen A (capybara), north of the spine.
    constexpr TileCoordsXY kPenATile{ 8, 12 };
    constexpr std::string_view kCapybara = "zoo.animal.capybara";

    uint64_t Fnv1a(const uint8_t* data, size_t length)
    {
        constexpr uint64_t kOffsetBasis = 0xcbf29ce484222325ULL;
        constexpr uint64_t kPrime = 0x100000001b3ULL;
        uint64_t hash = kOffsetBasis;
        for (size_t i = 0; i < length; i++)
            hash = (hash ^ data[i]) * kPrime;
        return hash;
    }

    // A hash of the zoo chunk as a park file would save it: everything the zoo module keeps between ticks.
    uint64_t ZooStateDigest(GameState_t& gameState)
    {
        MemoryStream ms;
        {
            OrcaStream os(ms, OrcaStream::Mode::writing);
            ReadWriteZooParkChunk(os, GetZooState(gameState), gameState);
        }
        return Fnv1a(static_cast<const uint8_t*>(ms.GetData()), ms.GetLength());
    }

    struct TickRecord
    {
        uint32_t tick{};
        std::array<std::byte, 20> checksum{};
        uint64_t zooDigest{};
        uint32_t rngS0{};
        uint32_t rngS1{};

        bool operator==(const TickRecord&) const = default;
    };

    struct Line
    {
        std::vector<TickRecord> ticks;
        uint32_t arrivals{};
    };

    bool IsWatchingAttraction(GameState_t& gameState, EntityId id, uint32_t peepId)
    {
        const auto* guest = gameState.entities.getEntity<Guest>(id);
        return guest != nullptr && guest->peepId == peepId && guest->state == PeepState::watching
            && (guest->currentSeat & kSeatFlagAttraction);
    }

    // Ticks one line, recording the checksum, the zoo digest and the RNG state every tick, and counting goals that
    // end with their guest watching (an arrival).
    Line RunLine(GameState_t& gameState, uint32_t ticks)
    {
        Line line;
        auto previous = GetZooState(gameState).attractionGoals.entries();
        for (uint32_t i = 0; i < ticks; i++)
        {
            gameStateUpdateLogic();
            auto current = GetZooState(gameState).attractionGoals.entries();
            for (const auto& [id, goal] : previous)
            {
                const auto it = current.find(id);
                const bool ended = it == current.end() || it->second.goal.chosenTick != goal.goal.chosenTick;
                if (ended && IsWatchingAttraction(gameState, id, goal.peepId))
                    line.arrivals++;
            }
            previous = std::move(current);
            line.ticks.push_back(TickRecord{ gameState.currentTicks, gameState.entities.getAllEntitiesChecksum().raw,
                                             ZooStateDigest(gameState), ScenarioRandState().s0,
                                             ScenarioRandState().s1 });
        }
        return line;
    }

    size_t CountAnimals()
    {
        size_t count = 0;
        for ([[maybe_unused]] auto* animal : EntityList<Animal>())
            count++;
        return count;
    }
} // namespace

class ZooMultiplayer : public ZooTestFixture
{
protected:
    // Builds m6-choice and plays it until a guest is on the way to a pen.
    void startWithGoalInFlight(uint64_t seed)
    {
        ZooSimConfig config;
        config.source = std::string(kScenario);
        config.days = 1;
        config.seed = seed;
        const auto result = RunZooSim(*context, config);
        ASSERT_TRUE(result.success) << result.error;
        for (uint32_t day = 0; day < kMaxWarmupDays && GetZooState(gameState()).attractionGoals.entries().empty(); day++)
            tickDays(1);
        ASSERT_FALSE(GetZooState(gameState()).attractionGoals.entries().empty())
            << "no goal in flight after " << kMaxWarmupDays << " days";
    }
};

TEST_F(ZooMultiplayer, GoalsSurviveMapTransfer)
{
    for (const auto seed : kSeeds)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        startWithGoalInFlight(seed);
        if (HasFatalFailure())
            return;

        auto& objectManager = context->GetObjectManager();
        MemoryStream transfer;
        ASSERT_TRUE(SaveParkForNetwork(gameState(), transfer, objectManager.GetPackableObjects()));
        const auto server = RunLine(gameState(), kLineTicks);

        transfer.SetPosition(0);
        ASSERT_TRUE(LoadParkFromNetwork(transfer, gameState()));
        GameLoadInit(); // as the client's map handler does after loading
        const auto client = RunLine(gameState(), kLineTicks);

        ASSERT_EQ(server.ticks.size(), client.ticks.size());
        for (size_t i = 0; i < server.ticks.size(); i++)
        {
            const auto& s = server.ticks[i];
            const auto& c = client.ticks[i];
            ASSERT_EQ(s.tick, c.tick) << "line tick " << i;
            ASSERT_TRUE(s.checksum == c.checksum) << "entity checksum differs at tick " << s.tick;
            ASSERT_EQ(s.zooDigest, c.zooDigest) << "zoo state differs at tick " << s.tick;
            ASSERT_TRUE(s.rngS0 == c.rngS0 && s.rngS1 == c.rngS1) << "RNG differs at tick " << s.tick;
        }
        RecordProperty("seed" + std::to_string(seed) + "Arrivals", std::to_string(server.arrivals));
        EXPECT_GT(server.arrivals, 0u) << "no goal arrived on the server";
        EXPECT_GT(client.arrivals, 0u) << "no goal arrived on the client";
    }
}

TEST_F(ZooMultiplayer, ZooActionsReplayWithoutChecksumFault)
{
    startWithGoalInFlight(kSeeds[0]);
    if (HasFatalFailure())
        return;
    auto& state = gameState();
    auto* replayManager = context->GetReplayManager();
    ASSERT_NE(replayManager, nullptr);
    const auto path = (std::filesystem::temp_directory_path() / "zoo-m8-multiplayer.parkrep").string();
    ASSERT_TRUE(replayManager->StartRecording(path));

    // Zoo actions played through the builder as a player in attach mode (D-1711), all before the recording's first
    // tick. Playback runs a tick's recorded actions after checking that tick's checksum; an action run between ticks
    // during recording lands before that checksum instead. The first tick has no checksum, so actions there replay
    // in the order they ran. (Upstream queues UI actions to the end of a tick and reconciles both orders with
    // NormaliseReplay.)
    const auto animalsBefore = CountAnimals();
    EntityId firstAnimal = EntityId::GetNull();
    for (auto* animal : EntityList<Animal>())
    {
        firstAnimal = animal->id;
        break;
    }
    ASSERT_FALSE(firstAnimal.IsNull());
    {
        ScriptedParkBuilder player(state, *context, ScriptedParkBuilder::Mode::attach);
        player.animal(kPenATile, kCapybara).zookeeper();
        const auto result = player.finish();
        ASSERT_TRUE(result.success) << result.error;
    }
    {
        const bool wasInUpdateCode = gInUpdateCode;
        gInUpdateCode = true; // run now, as the builder does, rather than queue it for the end of the next tick
        const AnimalRemoveAction remove(firstAnimal);
        const auto removed = GameActions::Execute(&remove, state);
        gInUpdateCode = wasInUpdateCode;
        ASSERT_EQ(removed.error, GameActions::Status::ok);
    }
    ASSERT_EQ(CountAnimals(), animalsBefore) << "the place and the remove did not both run";
    tickDays(kReplayDays);

    const auto recordedDigest = ZooStateDigest(state);
    ASSERT_TRUE(replayManager->StopRecording());

    replayManager->StartPlayback(path);
    while (replayManager->IsReplaying())
    {
        gameStateUpdateLogic();
        if (replayManager->IsPlaybackStateMismatching())
            break;
    }
    std::filesystem::remove(path);
    ASSERT_FALSE(replayManager->IsPlaybackStateMismatching()) << "replay hit a faulty checksum";
    EXPECT_EQ(ZooStateDigest(state), recordedDigest);
}

