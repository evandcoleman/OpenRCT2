/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The starter scenarios (D-1712) and the M7 acceptance invariants A2-A6 (docs/plans/2026-11-17-zoo-m7.md).

#include "ScopedOpenMode.h"
#include "ZooParkChunks.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <vector>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/RideCreateAction.h>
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
#include <openrct2/object/ObjectEntryManager.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/object/SceneryGroupEntry.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideEntry.h>
#include <openrct2/world/Scenery.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/scenario/ScenarioRepository.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/awards/ZooAwards.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/scenario/ZooObjectives.h>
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
    // A2's early-win run, kept for A4's and A6's shared player run (M12: no scenario is won this early, D-2211).
    constexpr uint32_t kPlayerDays = 60;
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

    // Shared runs: one per scenario per seed with the player and early completion (A6).
    const ScenarioRun& playerRun(const StarterScenario& s, uint64_t seed)
    {
        static std::map<std::pair<std::string, uint64_t>, ScenarioRun> runs;
        const auto key = std::make_pair(std::string(s.id), seed);
        if (!runs.contains(key))
            runs[key] = runScenario(s, seed, kPlayerDays, { { "player", "1" }, { "earlyCompletion", "1" } });
        return runs[key];
    }

    bool HasAnimalOf(std::string_view species)
    {
        const auto index = SpeciesIndex(species);
        for (const auto* animal : EntityList<Animal>())
            if (animal->speciesIndex == index)
                return true;
        return false;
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
    const auto& s = scenario("duckweed-common");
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

    loadAsScenario(scenario("harebell-heights"));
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

// D-3636: each species step does the research work for its own pair, so a new species is never invented from day 0:
// it waits at the end of every starter's uninvented list, or the starter leaves it out altogether (`absent`, D-3637:
// Fernley, whose aquarium research each extra queued species delays past the deadline). The species a starter may leave
// out are pinned here per starter, so a new one cannot be dropped from a queue unnoticed.
TEST_F(ZooStarterScenarios, NewSpeciesWaitInEveryStartersResearchQueue)
{
    constexpr std::array<std::string_view, 12> kNewSpecies = {
        "zoo.animal.ring_tailed_lemur", "zoo.animal.red_panda", "zoo.animal.giraffe",
        "zoo.animal.red_kangaroo",      "zoo.animal.lion",      "zoo.animal.elephant",
        "zoo.animal.gorilla",           "zoo.animal.white_rhino", "zoo.animal.tiger",
        "zoo.animal.polar_bear",        "zoo.animal.hippo",     "zoo.animal.nile_crocodile",
    };
    const std::map<std::string_view, std::vector<std::string_view>> kAllowedAbsent = {
        { "fernley",
          { "zoo.animal.giraffe", "zoo.animal.red_kangaroo", "zoo.animal.lion", "zoo.animal.elephant", "zoo.animal.gorilla",
            "zoo.animal.white_rhino", "zoo.animal.tiger", "zoo.animal.polar_bear", "zoo.animal.hippo",
            "zoo.animal.nile_crocodile" } },
    };
    for (const auto& s : StarterScenarios())
    {
        std::vector<std::string_view> queued;
        std::vector<std::string_view> left;
        for (const auto id : kNewSpecies)
            (std::ranges::find(s.absent, id) == s.absent.end() ? queued : left).push_back(id);
        const auto allowed = kAllowedAbsent.find(s.id);
        const std::vector<std::string_view> expectedLeft = allowed == kAllowedAbsent.end()
            ? std::vector<std::string_view>{}
            : allowed->second;
        EXPECT_EQ(left, expectedLeft) << s.id << ": the new species it leaves out are pinned to an explicit set";
        const std::vector<std::string_view> uninvented(s.uninvented.begin(), s.uninvented.end());
        ASSERT_GE(uninvented.size(), queued.size()) << s.id;
        EXPECT_TRUE(std::equal(queued.begin(), queued.end(), uninvented.end() - queued.size()))
            << s.id << ": the new species it keeps are appended last, in order";
        loadAsScenario(s);
        for (auto id : queued)
            EXPECT_FALSE(IsSpeciesResearched(gameState(), SpeciesIndex(id))) << s.id << " " << id << " invented at day 0";
    }
}

TEST_F(ZooStarterScenarios, ScenarioListShowsEveryScenario)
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

// A4: Harebell Heights refuses zebras until they are researched, and the player places each new species only after
// it is invented (M12: its player waits for research and cash, so the run goes to the objective's deadline).
TEST_F(ZooStarterScenarios, ResearchGatesNewSpecies)
{
    const auto& harebellHeights = scenario("harebell-heights");
    loadAsScenario(harebellHeights);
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

    const auto run = runScenario(
        harebellHeights, 1, kDaysPerGameYear * harebellHeights.objective.year, { { "player", "1" }, { "earlyCompletion", "1" } });
    ASSERT_TRUE(run.result.success) << run.result.error;
    EXPECT_LE(run.cpuSeconds, kMaxRunSeconds);
    for (auto id : harebellHeights.uninvented)
    {
        const std::string species(id);
        if (!run.placedDay.contains(species))
            continue;
        ASSERT_TRUE(run.inventedDay.contains(species)) << species;
        EXPECT_LT(run.inventedDay.at(species), run.placedDay.at(species)) << species;
    }
    EXPECT_TRUE(run.placedDay.contains("zoo.animal.zebra"));
}

// M21 (D-3112): Harebell's player finds the macaws and houses them in an aviary, which its goal asks for; Marshlight's
// finds the otters (D-3113).
TEST_F(ZooStarterScenarios, HarebellPlayerBuildsAnAviaryForTheMacaws)
{
    const auto& harebellHeights = scenario("harebell-heights");
    const auto run = runScenario(
        harebellHeights, 1, kDaysPerGameYear * harebellHeights.objective.year, { { "player", "1" }, { "earlyCompletion", "1" } });
    ASSERT_TRUE(run.result.success) << run.result.error;
    // The run's per-day tracker only knows the five original species, so look at the park it ended with.
    EXPECT_TRUE(IsSpeciesResearched(gameState(), SpeciesIndex("zoo.animal.scarlet_macaw")));
    EXPECT_TRUE(HasAnimalOf("zoo.animal.scarlet_macaw")) << "the player housed macaws";
    const auto facts = Zoo::CollectZooObjectiveFacts(gameState());
    EXPECT_GE(facts.speciesInKind[static_cast<size_t>(Zoo::ExhibitKind::aviary)], 1u) << "a species lives in an aviary";
}

TEST_F(ZooStarterScenarios, MarshlightResearchFindsTheOtters)
{
    const auto& marshlight = scenario("marshlight");
    const auto run = runScenario(marshlight, 1, kDaysPerGameYear * marshlight.objective.year, { { "player", "1" } });
    ASSERT_TRUE(run.result.success) << run.result.error;
    EXPECT_TRUE(IsSpeciesResearched(gameState(), SpeciesIndex("zoo.animal.otter"))) << "otters are in the research queue";
    EXPECT_EQ(run.result.final.objective.status, "success");
}

// A5: awards follow care. Slatefall Quarry with a pen opened earns worst animal care at its first month boundary;
// upstream awards still come to Harebell Heights' player (M12: best animal variety, which needs four species, comes
// too late in a run for this suite and moved to ZooScenarioBalanceLong.CompetentEarnsAnimalVariety). Upstream awards are a monthly draw of one random type (Award.cpp), so a run winning one is a lottery that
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
    const auto quarry = runScenario(scenario("slatefall-quarry"), 1, 32, { { "care", "0" } }, std::nullopt, openAPen);
    ASSERT_TRUE(quarry.result.success) << quarry.result.error;
    EXPECT_TRUE(HasAward(quarry.firstMonthAwards, ZooAwardId::kWorstAnimalCare));

    const auto isUpstream = [](uint16_t t) { return t < Sim::kFirstModuleAward; };
    bool upstream = false;
    for (const auto seed : kSeeds)
    {
        const auto harebellHeights = runScenario(scenario("harebell-heights"), seed, kPlayerDays, { { "player", "1" } });
        ASSERT_TRUE(harebellHeights.result.success) << harebellHeights.result.error;
        for (const auto& sample : harebellHeights.result.daily)
            upstream = upstream || std::any_of(sample.awards.begin(), sample.awards.end(), isUpstream);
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
    const auto& harebellHeights = scenario("harebell-heights");
    const auto again = runScenario(harebellHeights, 1, kPlayerDays, { { "player", "1" }, { "earlyCompletion", "1" } });
    EXPECT_EQ(ZooSimStatsToString(again.result), ZooSimStatsToString(playerRun(harebellHeights, 1).result));

    const auto savePath = (std::filesystem::temp_directory_path() / "zoo-m12-harebell-heights-day30.park").string();
    const auto first = runScenario(harebellHeights, 1, kReloadDay, { { "player", "1" } }, savePath);
    ASSERT_TRUE(first.result.success) << first.result.error;
    TickDays(gameState(), kAfterReloadDays);
    const auto continued = StateDump(gameState());

    ASSERT_TRUE(context->LoadParkFromFile(savePath));
    TickDays(gameState(), kAfterReloadDays);
    EXPECT_EQ(StateDump(gameState()), continued);
    std::filesystem::remove(savePath);
}

// M17 (part E, D-2713): a starter scenario opens with the zoo's scenery-window tabs, each listing the members the
// park carries. Built, saved and loaded as the player gets it.
TEST_F(ZooStarterScenarios, ScenariosOpenWithTheZooSceneryTabs)
{
    for (const auto& s : StarterScenarios())
    {
        const auto built = BuildStarterScenario(gameState(), *context, s);
        ASSERT_TRUE(built.success) << s.id << ": " << built.error;
        MemoryStream park;
        ExportStarterScenario(gameState(), park);
        park.SetPosition(0);
        ASSERT_TRUE(context->LoadParkFromStream(&park, std::string(s.id) + ".park", false, true)) << s.id;
        auto& objects = context->GetObjectManager();
        for (const auto group : { "zoo.scenery_group.plants", "zoo.scenery_group.fences", "zoo.scenery_group.care",
                                  "zoo.scenery_group.exhibits" })
        {
            const auto index = objects.GetLoadedObjectEntryIndex(group);
            ASSERT_NE(index, kObjectEntryIndexNull) << s.id << " " << group;
            const auto* entry = ObjectEntryManager::GetObjectEntry<SceneryGroupEntry>(index);
            ASSERT_NE(entry, nullptr);
            EXPECT_FALSE(entry->SceneryEntries.empty()) << s.id << " " << group << " has no members";
            EXPECT_TRUE(SceneryGroupIsInvented(index)) << s.id << " " << group;
            for (const auto& member : entry->SceneryEntries)
                EXPECT_TRUE(SceneryIsInvented(member)) << s.id << " " << group;
        }
    }
}

// ---- M18 step 12 (D-2809): starter rides and services; D-3226: the starting carousel is rct2.ride.mgr1 again;
// D-3459: every stall is one of RCT2's own, no starter offers a zoo.ride.* stall ----
namespace
{
    constexpr std::array<std::string_view, 4> kStartingServices{ "rct2.ride.mgr1", "rct2.ride.burgb", "rct2.ride.drnks",
                                                                 "rct2.ride.tlt1" };
    // What every scenario can research to begin with: the information kiosk, first aid and a souvenir stall.
    constexpr std::array<std::string_view, 3> kResearchableServices{ "rct2.ride.infok", "rct2.ride.faid1",
                                                                     "rct2.ride.souvs" };
    constexpr std::string_view kMiniatureRailway = "rct2.ride.nrl";
    constexpr std::array<std::string_view, 2> kServicedScenarios{ "duckweed-common", "harebell-heights" };
    // A starter offers the full run of RCT2 food, drink and gift stalls (D-3460); these are floors, not the exact count.
    constexpr size_t kMinFoodStalls = 20;
    constexpr size_t kMinDrinkStalls = 7;
    constexpr size_t kMinGiftShops = 5;

    bool HasRideResearch(const std::vector<ResearchItem>& items, std::string_view objectId)
    {
        auto& objects = GetContext()->GetObjectManager();
        return std::any_of(items.begin(), items.end(), [&](const ResearchItem& item) {
            if (item.type != Research::EntryType::ride)
                return false;
            const auto* object = objects.GetLoadedObject(ObjectType::ride, item.entryIndex);
            return object != nullptr && object->GetIdentifier() == objectId;
        });
    }

    // The distinct ride objects of one ride type on a research list.
    std::set<std::string> RideObjectsOfType(const std::vector<ResearchItem>& items, ride_type_t rideType)
    {
        auto& objects = GetContext()->GetObjectManager();
        std::set<std::string> ids;
        for (const auto& item : items)
        {
            if (item.type != Research::EntryType::ride || item.baseRideType != rideType)
                continue;
            if (const auto* object = objects.GetLoadedObject(ObjectType::ride, item.entryIndex); object != nullptr)
                ids.emplace(object->GetIdentifier());
        }
        return ids;
    }

    std::vector<ResearchItem> AllResearch(const GameState_t& gs)
    {
        auto all = gs.researchItemsInvented;
        all.insert(all.end(), gs.researchItemsUninvented.begin(), gs.researchItemsUninvented.end());
        return all;
    }
} // namespace

class ZooStarterScenariosRides : public ZooStarterScenarios
{
protected:
    void SetUp() override
    {
        ZooStarterScenarios::SetUp();
        if (std::getenv("ZOO_NO_RCT2") != nullptr)
            GTEST_SKIP() << "the test sets ZOO_NO_RCT2 itself";
        if (context->GetObjectRepository().FindObject(kMiniatureRailway) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
    }
};

// Duckweed and Harebell open with a carousel, RCT2's burger bar, drinks stall and toilets; every scenario can research
// an information kiosk, a first aid room and a souvenir stall.
TEST_F(ZooStarterScenariosRides, StartingServicesResearched)
{
    for (const auto& s : StarterScenarios())
    {
        const auto built = BuildStarterScenario(gameState(), *context, s);
        ASSERT_TRUE(built.success) << s.id << ": " << built.error;
        const bool serviced = std::find(kServicedScenarios.begin(), kServicedScenarios.end(), s.id)
            != kServicedScenarios.end();
        for (const auto id : kStartingServices)
            EXPECT_EQ(HasRideResearch(gameState().researchItemsInvented, id), serviced) << s.id << " starts with " << id;
        for (const auto id : kResearchableServices)
            EXPECT_TRUE(HasRideResearch(gameState().researchItemsUninvented, id)) << s.id << " can research " << id;
    }
}

// Evan's report (D-3459): the stalls looked like the open art, and there was one generic food stall where RCT2 has
// many. A starter park offers only RCT2's own stalls, never a zoo.ride.* one.
TEST_F(ZooStarterScenariosRides, NoStarterOffersAZooStall)
{
    for (const auto& s : StarterScenarios())
    {
        const auto built = BuildStarterScenario(gameState(), *context, s);
        ASSERT_TRUE(built.success) << s.id << ": " << built.error;
        auto& objects = GetContext()->GetObjectManager();
        for (const auto& item : AllResearch(gameState()))
        {
            if (item.type != Research::EntryType::ride)
                continue;
            const auto* object = objects.GetLoadedObject(ObjectType::ride, item.entryIndex);
            ASSERT_NE(object, nullptr) << s.id;
            const bool isServiceType = item.baseRideType == RIDE_TYPE_FOOD_STALL
                || item.baseRideType == RIDE_TYPE_DRINK_STALL || item.baseRideType == RIDE_TYPE_SHOP
                || item.baseRideType == RIDE_TYPE_TOILETS || item.baseRideType == RIDE_TYPE_INFORMATION_KIOSK
                || item.baseRideType == RIDE_TYPE_FIRST_AID || item.baseRideType == RIDE_TYPE_CASH_MACHINE;
            if (isServiceType)
                EXPECT_EQ(object->GetIdentifier().rfind("rct2.ride.", 0), 0u) << s.id << " offers " << object->GetIdentifier();
        }
    }
}

// Research reaches several distinct RCT2 food, drink and gift stalls, plus the kiosk, first aid, cash machine and
// toilets, and does it gradually: a starter opens with at most its three stalls.
TEST_F(ZooStarterScenariosRides, ResearchReachesTheFullRct2StallVariety)
{
    for (const auto& s : StarterScenarios())
    {
        const auto built = BuildStarterScenario(gameState(), *context, s);
        ASSERT_TRUE(built.success) << s.id << ": " << built.error;
        const auto all = AllResearch(gameState());
        EXPECT_GE(RideObjectsOfType(all, RIDE_TYPE_FOOD_STALL).size(), kMinFoodStalls) << s.id;
        EXPECT_GE(RideObjectsOfType(all, RIDE_TYPE_DRINK_STALL).size(), kMinDrinkStalls) << s.id;
        EXPECT_GE(RideObjectsOfType(all, RIDE_TYPE_SHOP).size(), kMinGiftShops) << s.id;
        for (const auto type : { RIDE_TYPE_TOILETS, RIDE_TYPE_INFORMATION_KIOSK, RIDE_TYPE_FIRST_AID, RIDE_TYPE_CASH_MACHINE })
            EXPECT_EQ(RideObjectsOfType(all, type).size(), 1u) << s.id << " ride type " << type;

        const auto& invented = gameState().researchItemsInvented;
        size_t openingStalls = 0;
        for (const auto type : { RIDE_TYPE_FOOD_STALL, RIDE_TYPE_DRINK_STALL, RIDE_TYPE_SHOP, RIDE_TYPE_TOILETS,
                                 RIDE_TYPE_INFORMATION_KIOSK, RIDE_TYPE_FIRST_AID, RIDE_TYPE_CASH_MACHINE })
            openingStalls += RideObjectsOfType(invented, type).size();
        EXPECT_LE(openingStalls, 3u) << s.id << " opens with too many stalls";
    }
}

TEST_F(ZooStarterScenariosRides, FernleyHasTransport)
{
    const auto built = BuildStarterScenario(gameState(), *context, scenario("fernley"));
    ASSERT_TRUE(built.success) << built.error;
    EXPECT_TRUE(HasRideResearch(gameState().researchItemsUninvented, kMiniatureRailway));
}

// The committed parks still load in open mode with their research lists intact (D-3226: open mode is not a goal, and
// the RCT2 stalls and carousel are refused there; the zoo's own stall objects keep their open-mode tests).
TEST_F(ZooStarterScenariosRides, LoadsInOpenMode)
{
    ScopedOpenMode openMode;
    for (const auto& s : StarterScenarios())
    {
        ASSERT_TRUE(context->LoadParkFromFile(CommittedPath(s), false, true)) << s.id;
        EXPECT_TRUE(HasRideResearch(gameState().researchItemsUninvented, kResearchableServices.front())) << s.id;
    }
}
