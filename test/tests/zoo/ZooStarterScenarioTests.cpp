/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The starter scenarios (D-1712) and the M7 acceptance invariants A2-A6 (docs/plans/2026-11-17-zoo-m7.md).

#include "ZooParkChunks.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <cstring>
#include <filesystem>
#include <map>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/GameState.h>
#include <openrct2/core/Compression.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Award.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/scenario/ScenarioRepository.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/awards/ZooAwards.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>
#include <variant>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // Long enough for each player to finish with early completion (Bramble Hill waits ~30 days for zebras).
    constexpr uint32_t kPlayerDays = 60;
    // Bramble Hill's third award month (variety is offered in months 3, 8, 13) has passed by then.
    constexpr uint32_t kVarietyDays = 100;
    constexpr uint32_t kReloadDay = 30;
    constexpr uint32_t kAfterReloadDays = 20;
    // Past a month boundary, so finances shift and research and weather move on.
    constexpr uint32_t kPlayedDays = 40;
    constexpr std::array<uint64_t, 3> kSeeds{ 1, 2, 3 };
    // A5: months' upstream award draws judged in a row, from one RNG state (each picks one of 17 types).
    constexpr uint32_t kAwardDraws = 64;
    constexpr std::pair<uint32_t, uint32_t> kDrawSeed{ 0x5EED0001, 0x5EED0002 };
    constexpr double kMaxRunSeconds = 5.0;
    constexpr uint32_t kDaysPerGameYear = 245; // March to October

    std::string CommittedPath(const StarterScenario& scenario)
    {
        return std::string(ZOO_SOURCE_DATA_DIR) + "/scenarios/" + std::string(scenario.id) + ".park";
    }


    ObjectEntryIndex SpeciesIndex(std::string_view id)
    {
        return GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(id);
    }

    bool HasAward(const std::vector<uint16_t>& awards, AwardType type)
    {
        return std::find(awards.begin(), awards.end(), static_cast<uint16_t>(type)) != awards.end();
    }

    // Ticks until `days` day boundaries have passed (the harness's day).
    void TickDays(GameState_t& gameState, uint32_t days)
    {
        for (uint32_t day = 0; day < days; day++)
        {
            const auto startDay = gameState.date.GetDay();
            const auto startMonth = gameState.date.GetMonthsElapsed();
            while (gameState.date.GetDay() == startDay && gameState.date.GetMonthsElapsed() == startMonth)
                gameStateUpdateLogic();
        }
    }

    // The snapshot the stats report, plus what it leaves out of research, as one comparable string.
    std::string StateDump(GameState_t& gameState)
    {
        ZooSimResult result;
        result.final = CaptureZooSimSnapshot(gameState);
        auto json = ZooSimStatsToJson(result);
        json["research"] = { { "stage", gameState.researchProgressStage },
                             { "progress", gameState.researchProgress },
                             { "uninvented", gameState.researchItemsUninvented.size() } };
        json["rng"] = gameState.scenarioRand.state().s0;
        return json.dump();
    }

    // A starter scenario run in the harness, with the days on which species were invented and first placed.
    struct ScenarioRun
    {
        ZooSimResult result;
        double seconds{};
        // CPU time, the harness budget's measure (D-1911): wall time swings with the host's load.
        double cpuSeconds{};
        std::map<std::string, uint32_t> inventedDay;
        std::map<std::string, uint32_t> placedDay;
        // Awards active right after the first month boundary.
        std::vector<uint16_t> firstMonthAwards;
    };
} // namespace

class ZooStarterScenarios : public ZooTestFixture
{
protected:
    const StarterScenario& scenario(std::string_view id)
    {
        const auto* found = FindStarterScenario(id);
        EXPECT_NE(found, nullptr) << id;
        return *found;
    }

    ScenarioRun runScenario(
        const StarterScenario& s, uint64_t seed, uint32_t days, std::vector<std::pair<std::string, std::string>> overrides,
        std::optional<std::string> savePark = std::nullopt, ScenarioPlayer player = {})
    {
        ScenarioRun run;
        ZooSimConfig config;
        config.source = CommittedPath(s);
        config.asScenario = true;
        config.days = days;
        config.seed = seed;
        config.check = true;
        config.overrides = std::move(overrides);
        config.playerLookup = FindStarterScenarioPlayer;
        config.savePark = std::move(savePark);
        config.player = std::move(player);
        uint32_t day = 1;
        int32_t lastDay = -1;
        bool sawFirstMonth = false;
        config.traceSink = [&](GameState_t& gs) {
            if (gs.date.GetDay() != lastDay)
            {
                if (lastDay != -1)
                    day++;
                lastDay = gs.date.GetDay();
            }
            for (auto species : ScriptedParkBuilder::kSpeciesObjects)
            {
                const std::string id(species);
                const auto index = SpeciesIndex(species);
                if (!run.inventedDay.contains(id) && IsSpeciesResearched(gs, index))
                    run.inventedDay[id] = day;
                if (!run.placedDay.contains(id))
                {
                    for (const auto* animal : EntityList<Animal>())
                    {
                        if (animal->speciesIndex == index)
                        {
                            run.placedDay[id] = day;
                            break;
                        }
                    }
                }
            }
            if (!sawFirstMonth && gs.date.GetMonthsElapsed() == 1)
            {
                sawFirstMonth = true;
                for (const auto& award : gs.park.currentAwards)
                    run.firstMonthAwards.push_back(static_cast<uint16_t>(award.type));
            }
        };
        const auto start = std::chrono::steady_clock::now();
        const auto cpuStart = std::clock();
        run.result = RunZooSim(*context, config);
        run.cpuSeconds = static_cast<double>(std::clock() - cpuStart) / CLOCKS_PER_SEC;
        run.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        return run;
    }

    // Shared runs: one per scenario per seed with the player and early completion (A2, A4, A6).
    const ScenarioRun& playerRun(const StarterScenario& s, uint64_t seed)
    {
        static std::map<std::pair<std::string, uint64_t>, ScenarioRun> runs;
        const auto key = std::make_pair(std::string(s.id), seed);
        if (!runs.contains(key))
            runs[key] = runScenario(s, seed, kPlayerDays, { { "player", "1" }, { "earlyCompletion", "1" } });
        return runs[key];
    }

    void loadAsScenario(const StarterScenario& s)
    {
        ASSERT_TRUE(context->LoadParkFromFile(CommittedPath(s), false, true)) << s.id;
    }
};

// The committed .park is exactly what the builder makes, chunk by chunk (the authoring chunk holds the build date).
TEST_F(ZooStarterScenarios, CommittedParksMatchTheBuilder)
{
    for (const auto& s : StarterScenarios())
    {
        const auto built = BuildStarterScenario(gameState(), *context, s);
        ASSERT_TRUE(built.success) << s.id << ": " << built.error;
        MemoryStream fresh;
        ExportStarterScenario(gameState(), fresh);
        fresh.SetPosition(0);
        auto freshChunks = ParkChunks(fresh);

        FileStream committedFile(CommittedPath(s), FileMode::open);
        auto committedChunks = ParkChunks(committedFile);
        freshChunks.erase(kAuthoringChunkId);
        committedChunks.erase(kAuthoringChunkId);
        ASSERT_FALSE(freshChunks.empty());
        EXPECT_EQ(freshChunks.size(), committedChunks.size()) << s.id;
        for (const auto& [id, bytes] : freshChunks)
        {
            EXPECT_TRUE(committedChunks.contains(id) && committedChunks[id] == bytes)
                << s.id << ": chunk 0x" << std::hex << id << " differs; regenerate with `openrct2-cli zoo scenarios "
                << ZOO_SOURCE_DATA_DIR << "/scenarios`";
        }
    }
}

// A scenario built after a played park is the same as one built before it: nothing the previous park left (older
// months' finances, ride-rating state, weather, research progress) reaches the saved file.
TEST_F(ZooStarterScenarios, BuildIgnoresThePreviousPark)
{
    const auto& s = scenario("willow-meadow");
    auto buildChunks = [&] {
        const auto built = BuildStarterScenario(gameState(), *context, s);
        EXPECT_TRUE(built.success) << built.error;
        MemoryStream stream;
        ExportStarterScenario(gameState(), stream);
        stream.SetPosition(0);
        auto chunks = ParkChunks(stream);
        chunks.erase(kAuthoringChunkId);
        return chunks;
    };
    const auto before = buildChunks();

    loadAsScenario(scenario("bramble-hill"));
    TickDays(gameState(), kPlayedDays);
    const auto after = buildChunks();

    EXPECT_EQ(before.size(), after.size());
    for (const auto& [id, bytes] : before)
        EXPECT_TRUE(after.contains(id) && after.at(id) == bytes) << "chunk 0x" << std::hex << id << " differs";
}

TEST_F(ZooStarterScenarios, LoadedAsAScenarioTheyStartAsSpecified)
{
    for (const auto& s : StarterScenarios())
    {
        loadAsScenario(s);
        const auto& gs = gameState();
        EXPECT_EQ(gs.scenarioOptions.name, s.name);
        EXPECT_EQ(gs.scenarioOptions.details, s.details);
        EXPECT_EQ(gs.scenarioOptions.category, s.category);
        EXPECT_EQ(ZooObjectiveFromObjective(gs.scenarioOptions.objective), s.objective) << s.id;
        EXPECT_EQ(gs.park.cash, s.cash) << s.id;
        EXPECT_EQ(gs.park.bankLoan, s.loan) << s.id;
        EXPECT_EQ(gs.park.maxBankLoan, s.maxLoan) << s.id;
        EXPECT_EQ(gs.researchFundingLevel, s.researchFunding) << s.id;
        EXPECT_EQ(gs.scenarioCompletedCompanyValue, kMoney64Undefined);
        EXPECT_EQ(gs.date.GetMonthsElapsed(), 0u);
        for (auto id : s.invented)
            EXPECT_TRUE(IsSpeciesResearched(gs, SpeciesIndex(id))) << s.id << " " << id;
        for (auto id : s.uninvented)
            EXPECT_FALSE(IsSpeciesResearched(gs, SpeciesIndex(id))) << s.id << " " << id;
        EXPECT_EQ(FindStarterScenarioFor(gs), &s);
    }
}

TEST_F(ZooStarterScenarios, ScenarioListShowsAllThree)
{
    auto* repository = GetScenarioRepository();
    ASSERT_NE(repository, nullptr);
    repository->Scan(LANGUAGE_ENGLISH_UK);
    for (const auto& s : StarterScenarios())
    {
        const ScenarioIndexEntry* found = nullptr;
        for (size_t i = 0; i < repository->GetCount(); i++)
        {
            const auto* entry = repository->GetByIndex(i);
            if (entry->Path.ends_with("/scenario/zoo/" + std::string(s.id) + ".park"))
                found = entry;
        }
        ASSERT_NE(found, nullptr) << s.id << " not listed (is `ninja install` up to date?)";
        EXPECT_EQ(found->Category, s.category);
        EXPECT_EQ(found->ObjectiveType, Scenario::ObjectiveType::module);
    }
}

// A2: the player completes each scenario before its deadline, with no animal outside its pen.
TEST_F(ZooStarterScenarios, PlayerCompletesEachScenario)
{
    for (const auto& s : StarterScenarios())
    {
        for (const auto seed : kSeeds)
        {
            const auto& run = playerRun(s, seed);
            ASSERT_TRUE(run.result.success) << s.id << " seed " << seed << ": " << run.result.error;
            const auto& objective = run.result.final.objective;
            EXPECT_EQ(objective.status, "success") << s.id << " seed " << seed;
            EXPECT_TRUE(objective.completedDay.has_value()) << s.id << " seed " << seed;
            EXPECT_EQ(run.result.violationCount, 0u) << s.id << " seed " << seed;
            RecordProperty(std::string(s.id) + "-seed" + std::to_string(seed) + "-completedDay",
                           static_cast<int>(objective.completedDay.value_or(0)));
            EXPECT_LE(run.seconds, kMaxRunSeconds) << s.id << " seed " << seed;
        }
    }
}

// A3: none is won by waiting; at its deadline the untouched scenario fails.
TEST_F(ZooStarterScenarios, NoScenarioIsWonByWaiting)
{
    for (const auto& s : StarterScenarios())
    {
        loadAsScenario(s);
        auto& gs = gameState();
        gs.date = Date{ static_cast<uint32_t>(MONTH_COUNT * s.objective.year), 0 };
        EXPECT_EQ(gs.scenarioOptions.objective.Check(gs.park, gs), Scenario::ObjectiveStatus::failure) << s.id;
    }
}

// M11 step 11 (D-2114): played to its deadline without early completion, the player still holds each objective;
// illness and dry troughs (M11) do not cost it the animals the objective counts.
TEST_F(ZooStarterScenarios, PlayerHoldsTheObjectiveToItsDeadline)
{
    constexpr uint64_t kSeed = 1;
    for (const auto& s : StarterScenarios())
    {
        const auto run = runScenario(s, kSeed, kDaysPerGameYear * s.objective.year, { { "player", "1" } });
        ASSERT_TRUE(run.result.success) << s.id << ": " << run.result.error;
        EXPECT_EQ(run.result.final.objective.status, "success") << s.id;
        EXPECT_EQ(run.result.violationCount, 0u) << s.id;
        EXPECT_EQ(run.result.final.care.illnessDeaths, 0u) << s.id;
        EXPECT_LE(run.cpuSeconds, kMaxRunSeconds) << s.id;
    }
}

// L7 (M9): no founder dies of old age before its scenario's deadline. The starter pens are too full to breed, so a
// founder lost before the deadline is lost for good and can fail an animal-count or species objective.
TEST_F(ZooStarterScenarios, FoundersOutliveTheObjectiveDeadline)
{
    for (const auto& s : StarterScenarios())
    {
        loadAsScenario(s);
        const uint32_t deadlineDays = kDaysPerGameYear * s.objective.year;
        uint32_t founders = 0;
        for (const auto* animal : EntityList<Animal>())
        {
            ASSERT_GT(animal->lifespanDays, 0) << s.id << " animal " << animal->id.ToUnderlying();
            EXPECT_GT(animal->lifespanDays - animal->ageDays, static_cast<int>(deadlineDays))
                << s.id << " animal " << animal->id.ToUnderlying() << " lives " << animal->lifespanDays << " days, aged "
                << animal->ageDays;
            founders++;
        }
        EXPECT_GT(founders, 0u) << s.id;
    }
}

// M12 (D-2206): each starter scenario's pens can breed: an adult female and an adult male of the pen's species, and
// room for that species' largest litter (D-1905). The advanced scenarios start in trouble on purpose (D-2209).
TEST_F(ZooStarterScenarios, StarterPensCanBreed)
{
    auto& objects = GetContext()->GetObjectManager();
    for (const auto& s : StarterScenarios())
    {
        if (s.advanced)
            continue;
        loadAsScenario(s);
        const auto& pens = GetZooState(gameState()).enclosures.all();
        ASSERT_FALSE(pens.empty()) << s.id;
        for (const auto& pen : pens)
        {
            uint32_t headcount = 0;
            uint32_t females = 0;
            uint32_t males = 0;
            const AnimalObject* species = nullptr;
            for (const auto* animal : EntityList<Animal>())
            {
                if (animal->enclosure != pen.id)
                    continue;
                const auto* object = objects.GetLoadedObject<AnimalObject>(animal->speciesIndex);
                ASSERT_NE(object, nullptr);
                EXPECT_TRUE(species == nullptr || species == object) << s.id << ": one species a pen";
                species = object;
                headcount++;
                if (animal->lifeStage(object) == LifeStage::adult)
                    (animal->sex == AnimalSex::female ? females : males)++;
            }
            ASSERT_NE(species, nullptr) << s.id << ": pen " << pen.id.ToUnderlying() << " is empty";
            const auto& life = species->getSpecies();
            ASSERT_TRUE(life.lifecycle.has_value());
            const auto label = std::string(s.id) + " " + std::string(species->GetIdentifier());
            EXPECT_GE(females, 1u) << label;
            EXPECT_GE(males, 1u) << label;
            const auto capacity = PenCapacity(static_cast<uint32_t>(pen.tiles.size()), life.spacePerAnimal);
            EXPECT_LE(headcount + life.lifecycle->litterMax, capacity) << label << ": no room for a litter";
        }
    }
}

// M12 (D-2206): left alone, the first starter scenario's pens have young within 120 days.
TEST_F(ZooStarterScenarios, StarterPenBirthWithin120Days)
{
    constexpr uint32_t kDays = 120;
    const auto run = runScenario(StarterScenarios().front(), 1, kDays, {});
    ASSERT_TRUE(run.result.success) << run.result.error;
    EXPECT_GE(run.result.final.births, 1u);
    EXPECT_EQ(run.result.violationCount, 0u);
    EXPECT_LE(run.cpuSeconds, kMaxRunSeconds);
}

// A4: Bramble Hill refuses zebras until they are researched, and the player places each new species only after
// it is invented.
TEST_F(ZooStarterScenarios, ResearchGatesNewSpecies)
{
    const auto& brambleHill = scenario("bramble-hill");
    loadAsScenario(brambleHill);
    {
        ScriptedParkBuilder builder(gameState(), *context, ScriptedParkBuilder::Mode::attach);
        BuildSpinePen(builder, { 14, 17 }, 4, 16, PenSpec{ "zoo.animal.zebra", 0 }, kSteelFenceObject);
        ASSERT_TRUE(builder.finish().success);
    }
    AnimalPlaceAction place(TileCoordsXY{ 15, 18 }.toCoordsXY(), SpeciesIndex("zoo.animal.zebra"));
    gInUpdateCode = true;
    const auto refused = GameActions::Execute(&place, gameState());
    gInUpdateCode = false;
    EXPECT_EQ(refused.error, GameActions::Status::disallowed);
    EXPECT_EQ(std::get<StringId>(refused.errorMessage), STR_ZOO_SPECIES_NOT_RESEARCHED);

    const auto& run = playerRun(brambleHill, 1);
    ASSERT_TRUE(run.result.success) << run.result.error;
    for (auto id : brambleHill.uninvented)
    {
        const std::string species(id);
        if (!run.placedDay.contains(species))
            continue;
        ASSERT_TRUE(run.inventedDay.contains(species)) << species;
        EXPECT_LT(run.inventedDay.at(species), run.placedDay.at(species)) << species;
    }
    EXPECT_TRUE(run.placedDay.contains("zoo.animal.zebra"));
}

// A5: awards follow care. The neglected Old Quarry earns worst animal care at its first month boundary; Bramble
// Hill's player earns best animal variety before the objective is decided, on every seed; upstream awards still
// come. Upstream awards are a monthly draw of one random type (Award.cpp), so a run winning one is a lottery that
// every change to the draws moves (M9's conception rolls, D-1909; M11's refills and care rolls, D-2117). Instead,
// in the zoo the last run leaves, the month's draw is judged under many RNG states: an upstream award the park
// deserves must still be granted.
TEST_F(ZooStarterScenarios, AwardsFollowCare)
{
    // An escape, staged (M12 dropped the quarry's weak panel, D-2206): the first pen's west panel taken out on day 1.
    // Without the care pass (D-2119, D-2120): with it the escapees go to a sanctuary within the month, so no animal
    // is still loose when the first award is drawn.
    const ScenarioPlayer openAPen{ PlayerStep{ "open a pen", nullptr, [](ScriptedParkBuilder& b) {
                                                  const auto& pens = GetZooState(getGameState()).enclosures.all();
                                                  b.removeFence(pens.front().tiles.front(), 0);
                                              } } };
    const auto oldQuarry = runScenario(scenario("old-quarry"), 1, 32, { { "care", "0" } }, std::nullopt, openAPen);
    ASSERT_TRUE(oldQuarry.result.success) << oldQuarry.result.error;
    EXPECT_TRUE(HasAward(oldQuarry.firstMonthAwards, ZooAwardId::kWorstAnimalCare));

    const auto isUpstream = [](uint16_t t) { return t < Sim::kFirstModuleAward; };
    bool upstream = false;
    for (const auto seed : kSeeds)
    {
        const auto brambleHill = runScenario(scenario("bramble-hill"), seed, kVarietyDays, { { "player", "1" } });
        ASSERT_TRUE(brambleHill.result.success) << brambleHill.result.error;
        EXPECT_EQ(brambleHill.result.final.objective.status, "undecided") << seed;
        bool variety = false;
        for (const auto& sample : brambleHill.result.daily)
        {
            variety = variety || HasAward(sample.awards, ZooAwardId::kBestAnimalVariety);
            upstream = upstream || std::any_of(sample.awards.begin(), sample.awards.end(), isUpstream);
        }
        EXPECT_TRUE(variety) << seed;
    }
    auto& park = gameState().park;
    park.flags.set(ParkFlag::parkOpen);
    ScenarioRandSeed(kDrawSeed.first, kDrawSeed.second);
    for (uint32_t draw = 0; draw < kAwardDraws && !upstream; draw++)
    {
        park.currentAwards.clear();
        AwardUpdateAll();
        upstream = std::any_of(park.currentAwards.begin(), park.currentAwards.end(), [&](const Award& award) {
            return isUpstream(static_cast<uint16_t>(award.type));
        });
    }
    EXPECT_TRUE(upstream);
}

// A6: the player's run is deterministic, and a save and reload mid-run continues identically.
TEST_F(ZooStarterScenarios, PlayerRunIsDeterministicAndSurvivesReload)
{
    const auto& brambleHill = scenario("bramble-hill");
    const auto again = runScenario(brambleHill, 1, kPlayerDays, { { "player", "1" }, { "earlyCompletion", "1" } });
    EXPECT_EQ(ZooSimStatsToString(again.result), ZooSimStatsToString(playerRun(brambleHill, 1).result));

    const auto savePath = (std::filesystem::temp_directory_path() / "zoo-m7-bramble-hill-day30.park").string();
    const auto first = runScenario(brambleHill, 1, kReloadDay, { { "player", "1" } }, savePath);
    ASSERT_TRUE(first.result.success) << first.result.error;
    TickDays(gameState(), kAfterReloadDays);
    const auto continued = StateDump(gameState());

    ASSERT_TRUE(context->LoadParkFromFile(savePath));
    TickDays(gameState(), kAfterReloadDays);
    EXPECT_EQ(StateDump(gameState()), continued);
    std::filesystem::remove(savePath);
}
