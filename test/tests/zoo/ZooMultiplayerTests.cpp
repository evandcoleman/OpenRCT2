/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// PLAN M8 step 7 (D-1810): zoo state survives a multiplayer map transfer, and zoo actions replay without a checksum
// fault. M9 step 9 adds a pregnancy carried across a transfer and the breeding switch and sale in a replay. M11 step 11
// adds a recapture lead and a treatment carried across a transfer, and a vet's hire in a replay. The transfer goes through the same save and load functions the server and client use
// (park/NetworkPark), then the server's line and the client's line are ticked and compared tick by tick.

#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <functional>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/ReplayManager.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/core/OrcaStream.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/park/NetworkPark.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalRemoveAction.h>
#include <openrct2/zoo/actions/AnimalSellAction.h>
#include <openrct2/zoo/actions/AquariumStockAction.h>
#include <openrct2/zoo/actions/AquariumTankAddAction.h>
#include <openrct2/zoo/actions/AquariumTankRemoveAction.h>
#include <openrct2/zoo/actions/EnclosureSetBreedingAction.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Track.h>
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
    // M9: a capybara pair in a 6x6 pen, the park closed (guests have their own transfer test above).
    constexpr std::string_view kBreedingScenario = "scripted:m9-breeding";
    constexpr uint32_t kMaxDaysToConceive = 120;
    constexpr uint32_t kMaxTicksPerDay = 546;
    constexpr uint32_t kGestationDays = 30; // zoo.animal.capybara
    constexpr uint32_t kMaxTicksToBirth = (kGestationDays + 2) * kMaxTicksPerDay;
    // M11: m11-escape has the west middle panel out until the day-4 repair (D-2121); m11-sick's vet treats. Which animals
    // are still outside at the repair is chance, so the lead test lets one out itself when none is (D-3595).
    constexpr std::string_view kEscapeScenario = "scripted:m11-escape";
    constexpr uint64_t kEscapeSeed = 2;
    constexpr uint32_t kEscapeRunDays = 4; // through the repair at the start of day 4
    constexpr std::string_view kSickScenario = "scripted:m11-sick";
    constexpr std::string_view kSickNoVetScenario = "scripted:m11-sick-novet";
    constexpr uint32_t kMaxCareTicks = 6 * kMaxTicksPerDay;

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

    // Plays the recording back and digests the zoo state at `recordedTick`, the tick the recording's digest was taken
    // at: playback runs one tick past it, which the per-tick motion state (D-2706) would show.
    uint64_t PlayBackToTick(IReplayManager& replayManager, const std::string& path, GameState_t& gameState, uint32_t recordedTick)
    {
        replayManager.StartPlayback(path);
        uint64_t digest = 0;
        while (replayManager.IsReplaying())
        {
            gameStateUpdateLogic();
            if (gameState.currentTicks == recordedTick)
                digest = ZooStateDigest(gameState);
            if (replayManager.IsPlaybackStateMismatching())
                break;
        }
        return digest;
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
    // end with their guest watching (an arrival). Stops early after a tick on which `done` holds.
    Line RunLine(GameState_t& gameState, uint32_t ticks, const std::function<bool()>& done = {})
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
            if (done && done())
                break;
        }
        return line;
    }

    // The first tick at which the two lines differ, as a message; empty when they match tick for tick.
    std::string FirstDifference(const Line& server, const Line& client)
    {
        if (server.ticks.size() != client.ticks.size())
            return "line lengths differ";
        for (size_t i = 0; i < server.ticks.size(); i++)
        {
            const auto& s = server.ticks[i];
            const auto& c = client.ticks[i];
            if (s.tick != c.tick)
                return "tick numbers differ at line tick " + std::to_string(i);
            if (s.checksum != c.checksum)
                return "entity checksum differs at tick " + std::to_string(s.tick);
            if (s.zooDigest != c.zooDigest)
                return "zoo state differs at tick " + std::to_string(s.tick);
            if (s.rngS0 != c.rngS0 || s.rngS1 != c.rngS1)
                return "RNG differs at tick " + std::to_string(s.tick);
        }
        return {};
    }

    const Animal* FindExpecting()
    {
        for (const auto* animal : EntityList<Animal>())
        {
            if (animal->isPregnant() && animal->pregnancyDays > 0)
                return animal;
        }
        return nullptr;
    }

    Animal* FindInState(AnimalState state)
    {
        for (auto* animal : EntityList<Animal>())
        {
            if (animal->state == state)
                return animal;
        }
        return nullptr;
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

    // Runs a scripted park, closed to guests, for `days`.
    void startClosed(std::string_view source, uint64_t seed, uint32_t days)
    {
        ZooSimConfig config;
        config.source = std::string(source);
        config.days = days;
        config.seed = seed;
        config.overrides = { { "parkOpen", "0" } };
        const auto result = RunZooSim(*context, config);
        ASSERT_TRUE(result.success) << result.error;
    }

    // An escapee for the keeper to lead home: when none is outside (the run's own are all back in), the first housed
    // animal is put on the tile outside the west middle of its pen, as a breach would leave it.
    bool EnsureAnEscapee()
    {
        if (FindInState(AnimalState::unhoused) != nullptr)
            return true;
        auto& zoo = GetZooState(gameState());
        for (auto* animal : EntityList<Animal>())
        {
            const auto* pen = animal->isHoused() ? zoo.enclosures.get(animal->enclosure) : nullptr;
            if (pen == nullptr || pen->tiles.empty())
                continue;
            const auto west = std::min_element(pen->tiles.begin(), pen->tiles.end(), [](const auto& a, const auto& b) {
                return a.x < b.x;
            })->x;
            const auto middleY = pen->tiles[pen->tiles.size() / 2].y;
            const auto loose = TileCoordsXY{ west - 1, middleY }.toCoordsXY().toTileCentre();
            animal->homeTile = pen->tiles.front();
            animal->enclosure = EnclosureId::GetNull();
            animal->moveTo({ loose, TileElementHeight(loose) });
            zoo.enclosuresDirty = true;
            return true;
        }
        return false;
    }

    // Ticks until `ready` holds; false if it never does within `ticks`.
    static bool TickUntil(uint32_t ticks, const std::function<bool()>& ready)
    {
        for (uint32_t i = 0; i < ticks && !ready(); i++)
            gameStateUpdateLogic();
        return ready();
    }

    // Transfers the park as the server does, ticks the server's line until `done`, reloads the transfer on the
    // client and ticks the same number of ticks; both lines must match every tick.
    void expectTransferMatches(uint32_t maxTicks, const std::function<bool()>& done)
    {
        auto& state = gameState();
        MemoryStream transfer;
        ASSERT_TRUE(SaveParkForNetwork(state, transfer, context->GetObjectManager().GetPackableObjects()));
        const auto server = RunLine(state, maxTicks, done);
        ASSERT_TRUE(done()) << "the job did not finish on the server within " << maxTicks << " ticks";

        transfer.SetPosition(0);
        ASSERT_TRUE(LoadParkFromNetwork(transfer, state));
        GameLoadInit(); // as the client's map handler does after loading
        const auto client = RunLine(state, static_cast<uint32_t>(server.ticks.size()));
        EXPECT_TRUE(done()) << "the job did not finish on the client";
        const auto difference = FirstDifference(server, client);
        EXPECT_TRUE(difference.empty()) << difference;
        RecordProperty("lineTicks", static_cast<int>(server.ticks.size()));
    }

    // Builds m9-breeding (park closed) and plays it until a female is at least a day into a pregnancy.
    void startMidPregnancy(uint64_t seed)
    {
        ZooSimConfig config;
        config.source = std::string(kBreedingScenario);
        config.days = 1;
        config.seed = seed;
        config.overrides = { { "parkOpen", "0" } };
        const auto result = RunZooSim(*context, config);
        ASSERT_TRUE(result.success) << result.error;
        for (uint32_t day = 0; day < kMaxDaysToConceive && FindExpecting() == nullptr; day++)
            tickDays(1);
        ASSERT_NE(FindExpecting(), nullptr) << "no pregnancy after " << kMaxDaysToConceive << " days";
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

// M9: a pregnancy under way crosses the transfer, and both lines stay identical every tick until the young are born.
TEST_F(ZooMultiplayer, PregnancySurvivesMapTransfer)
{
    for (const auto seed : kSeeds)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        startMidPregnancy(seed);
        if (HasFatalFailure())
            return;

        auto& state = gameState();
        const auto births = GetZooState(state).lifecycleTotals.births;
        const auto bornSince = [&state, births]() { return GetZooState(state).lifecycleTotals.births > births; };
        MemoryStream transfer;
        ASSERT_TRUE(SaveParkForNetwork(state, transfer, context->GetObjectManager().GetPackableObjects()));
        const auto server = RunLine(state, kMaxTicksToBirth, bornSince);
        ASSERT_TRUE(bornSince()) << "no birth on the server within " << kMaxTicksToBirth << " ticks";

        transfer.SetPosition(0);
        ASSERT_TRUE(LoadParkFromNetwork(transfer, state));
        GameLoadInit(); // as the client's map handler does after loading
        ASSERT_EQ(GetZooState(state).lifecycleTotals.births, births);
        const auto client = RunLine(state, static_cast<uint32_t>(server.ticks.size()));
        EXPECT_TRUE(bornSince()) << "no birth on the client";
        const auto difference = FirstDifference(server, client);
        EXPECT_TRUE(difference.empty()) << difference;
        RecordProperty("seed" + std::to_string(seed) + "TicksToBirth", static_cast<int>(server.ticks.size()));
    }
}

// M9: the breeding switch and a sale replay without a checksum fault.
TEST_F(ZooMultiplayer, BreedingToggleAndSaleReplay)
{
    startMidPregnancy(kSeeds[0]);
    if (HasFatalFailure())
        return;
    auto& state = gameState();
    auto* replayManager = context->GetReplayManager();
    ASSERT_NE(replayManager, nullptr);
    const auto path = (std::filesystem::temp_directory_path() / "zoo-m9-multiplayer.parkrep").string();
    ASSERT_TRUE(replayManager->StartRecording(path));

    // Both run before the recording's first tick, as in ZooActionsReplayWithoutChecksumFault below. The sale is
    // of the male, so the expecting mother still gives birth during the replay.
    const auto& zoo = GetZooState(state);
    ASSERT_EQ(zoo.enclosures.all().size(), 1u);
    const auto pen = zoo.enclosures.all().front().id;
    EntityId male = EntityId::GetNull();
    for (const auto* animal : EntityList<Animal>())
    {
        if (animal->sex == AnimalSex::male)
            male = animal->id;
    }
    ASSERT_FALSE(male.IsNull());
    {
        const bool wasInUpdateCode = gInUpdateCode;
        gInUpdateCode = true; // run now rather than queue it for the end of the next tick
        const EnclosureSetBreedingAction toggle(pen, false);
        EXPECT_EQ(GameActions::Execute(&toggle, state).error, GameActions::Status::ok);
        const AnimalSellAction sell(male);
        EXPECT_EQ(GameActions::Execute(&sell, state).error, GameActions::Status::ok);
        gInUpdateCode = wasInUpdateCode;
    }
    ASSERT_FALSE(zoo.enclosures.all().front().breedingAllowed);
    ASSERT_EQ(zoo.lifecycleTotals.sales, 1u);
    const auto births = zoo.lifecycleTotals.births;
    tickDays(kGestationDays + 1);
    EXPECT_GT(GetZooState(state).lifecycleTotals.births, births) << "the pregnancy under way did not end in a birth";

    const auto recordedDigest = ZooStateDigest(state);
    const auto recordedTick = state.currentTicks;
    ASSERT_TRUE(replayManager->StopRecording());

    const auto replayed = PlayBackToTick(*replayManager, path, state, recordedTick);
    std::filesystem::remove(path);
    ASSERT_FALSE(replayManager->IsPlaybackStateMismatching()) << "replay hit a faulty checksum";
    EXPECT_EQ(replayed, recordedDigest);
    EXPECT_EQ(GetZooState(state).lifecycleTotals.sales, 1u);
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
    const auto recordedTick = state.currentTicks;
    ASSERT_TRUE(replayManager->StopRecording());

    const auto replayed = PlayBackToTick(*replayManager, path, state, recordedTick);
    std::filesystem::remove(path);
    ASSERT_FALSE(replayManager->IsPlaybackStateMismatching()) << "replay hit a faulty checksum";
    EXPECT_EQ(replayed, recordedDigest);
}


// M24 (D-3428): the aquarium's tank and stock actions, recorded and played back, leave the same tanks and no checksum
// fault. The replay starts from the park saved when recording began, so it needs the aquariums in the zoo chunk.
TEST_F(ZooMultiplayer, AquariumActionsReplayWithoutChecksumFault)
{
    constexpr std::array kTankSpecies{ std::string_view("zoo.animal.clownfish"), std::string_view("zoo.animal.moon_jelly") };
    seed();
    ScriptedParkBuilder builder(gameState(), *context);
    const auto built = builder.map(24, 24)
                           .flatLand(14)
                           .ownAll()
                           .pathLine({ 2, 10 }, { 14, 10 })
                           .ride("zoo.ride.aquarium")
                           .track(TrackElemType::flatTrack3x3, { 8, 13 }, 0, 14 * kCoordsZStep)
                           .rideEntrance({ 7, 11 })
                           .rideExit({ 9, 11 })
                           .openRide(0)
                           .researchAnimals(kTankSpecies, {})
                           .finish();
    ASSERT_TRUE(built.success) << built.error;
    ASSERT_EQ(built.rides.size(), 1u);
    const auto ride = built.rides.front();
    auto& state = gameState();
    state.park.cash = 1'000'000;
    auto& objects = context->GetObjectManager();
    const auto clownfish = objects.GetLoadedObjectEntryIndex(kTankSpecies[0]);
    const auto jelly = objects.GetLoadedObjectEntryIndex(kTankSpecies[1]);

    auto* replayManager = context->GetReplayManager();
    ASSERT_NE(replayManager, nullptr);
    const auto path = (std::filesystem::temp_directory_path() / "zoo-m24-aquarium.parkrep").string();
    ASSERT_TRUE(replayManager->StartRecording(path));
    {
        const bool wasInUpdateCode = gInUpdateCode;
        gInUpdateCode = true; // run now rather than queue it for the end of the next tick
        const auto run = [&state](const GameActions::GameAction& action) {
            return GameActions::Execute(&action, state).error;
        };
        EXPECT_EQ(run(AquariumTankAddAction(ride, DisplayKind::reef)), GameActions::Status::ok);
        EXPECT_EQ(run(AquariumTankAddAction(ride, DisplayKind::jellyfish)), GameActions::Status::ok);
        EXPECT_EQ(run(AquariumTankAddAction(ride, DisplayKind::reef)), GameActions::Status::ok);
        EXPECT_EQ(run(AquariumStockAction(ride, 0, clownfish, 6)), GameActions::Status::ok);
        EXPECT_EQ(run(AquariumStockAction(ride, 1, jelly, 4)), GameActions::Status::ok);
        EXPECT_EQ(run(AquariumStockAction(ride, 0, clownfish, -2)), GameActions::Status::ok);
        EXPECT_EQ(run(AquariumTankRemoveAction(ride, 2)), GameActions::Status::ok);
        gInUpdateCode = wasInUpdateCode;
    }
    tickDays(kReplayDays);
    const auto recorded = GetZooState(state).aquariums;
    ASSERT_NE(recorded.find(ride), nullptr);
    ASSERT_EQ(recorded.find(ride)->tanks.size(), 2u);
    const auto recordedDigest = ZooStateDigest(state);
    const auto recordedTick = state.currentTicks;
    ASSERT_TRUE(replayManager->StopRecording());

    const auto replayed = PlayBackToTick(*replayManager, path, state, recordedTick);
    std::filesystem::remove(path);
    ASSERT_FALSE(replayManager->IsPlaybackStateMismatching()) << "replay hit a faulty checksum";
    EXPECT_EQ(replayed, recordedDigest);
    EXPECT_EQ(GetZooState(state).aquariums, recorded);
}

// M11: a keeper leading an escapee home crosses the transfer; both lines match until the animal is housed again.
TEST_F(ZooMultiplayer, RecaptureSurvivesMapTransferMidLead)
{
    startClosed(kEscapeScenario, kEscapeSeed, kEscapeRunDays);
    if (HasFatalFailure())
        return;
    ASSERT_TRUE(EnsureAnEscapee()) << "a pen to let one out of";
    ASSERT_TRUE(TickUntil(kMaxCareTicks, [] { return FindInState(AnimalState::led) != nullptr; }))
        << "no keeper leading an escapee home";
    const auto led = FindInState(AnimalState::led)->id;
    auto& state = gameState();
    const auto recaptures = GetZooState(state).careTotals.recaptures;
    expectTransferMatches(kMaxCareTicks, [&state, led, recaptures] {
        const auto* animal = state.entities.getEntity<Animal>(led);
        return animal != nullptr && animal->isHoused() && GetZooState(state).careTotals.recaptures > recaptures;
    });
}

// M11: a vet treating its patient crosses the transfer; both lines match until the treatment is done.
TEST_F(ZooMultiplayer, TreatmentSurvivesMapTransfer)
{
    startClosed(kSickScenario, kSeeds[0], 1);
    if (HasFatalFailure())
        return;
    if (FindInState(AnimalState::beingTreated) == nullptr)
    {
        for (auto* animal : EntityList<Animal>())
        {
            animal->condition = AnimalCondition::ill;
            break;
        }
    }
    ASSERT_TRUE(TickUntil(kMaxCareTicks, [] { return FindInState(AnimalState::beingTreated) != nullptr; }))
        << "no animal under treatment";
    auto& state = gameState();
    const auto treatments = GetZooState(state).careTotals.treatments;
    expectTransferMatches(kMaxCareTicks, [&state, treatments] {
        return GetZooState(state).careTotals.treatments > treatments;
    });
}

// M11: hiring a vet replays without a checksum fault, and the vet's treatment with it.
TEST_F(ZooMultiplayer, HireVetReplay)
{
    startClosed(kSickNoVetScenario, kSeeds[0], 1);
    if (HasFatalFailure())
        return;
    auto& state = gameState();
    for (auto* animal : EntityList<Animal>())
    {
        animal->condition = AnimalCondition::ill;
        break;
    }
    auto* replayManager = context->GetReplayManager();
    ASSERT_NE(replayManager, nullptr);
    const auto path = (std::filesystem::temp_directory_path() / "zoo-m11-multiplayer.parkrep").string();
    ASSERT_TRUE(replayManager->StartRecording(path));
    {
        // Before the recording's first tick, as in ZooActionsReplayWithoutChecksumFault.
        const bool wasInUpdateCode = gInUpdateCode;
        gInUpdateCode = true;
        GameActions::StaffHireNewAction hire(true, StaffType::vet, kObjectEntryIndexNull, 0);
        EXPECT_EQ(GameActions::Execute(&hire, state).error, GameActions::Status::ok);
        gInUpdateCode = wasInUpdateCode;
    }
    const auto treatments = GetZooState(state).careTotals.treatments;
    ASSERT_TRUE(TickUntil(kMaxCareTicks, [&state, treatments] {
        return GetZooState(state).careTotals.treatments > treatments;
    })) << "the new vet treated nobody";

    const auto recordedDigest = ZooStateDigest(state);
    const auto recordedTick = state.currentTicks;
    const auto recordedTreatments = GetZooState(state).careTotals.treatments;
    ASSERT_TRUE(replayManager->StopRecording());

    const auto replayed = PlayBackToTick(*replayManager, path, state, recordedTick);
    std::filesystem::remove(path);
    ASSERT_FALSE(replayManager->IsPlaybackStateMismatching()) << "replay hit a faulty checksum";
    EXPECT_EQ(replayed, recordedDigest);
    EXPECT_EQ(GetZooState(state).careTotals.treatments, recordedTreatments);
}
