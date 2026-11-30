/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M31 (D-3800, D-3805): the generic auto-player, `--set player=generic`, on a small park with a flat owned plot beside
// its path (generic-plot.json). The fixture also has a road outside the park, (13,1)-(13,9), beside an owned strip: the
// first site row by row, which the player must not gate onto. ZooGenericPlayerLong plays Duckweed Common to its deadline, only with ZOO_LONG_TESTS=1.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutJson.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/scenario/GenericPlayer.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    namespace fs = std::filesystem;

    // The fixture's own pen, north of the spine path on y 16. The land north of the path beyond it is not the park's.
    constexpr TileCoordsXY kOwnPenTile{ 8, 10 };
    constexpr uint32_t kFullOwnPen = 6; // 24 tiles at the capybara's 4 a head
    constexpr uint32_t kFewDays = 5;
    constexpr uint32_t kCashDays = 30;
    constexpr uint32_t kReloadDay = 20;
    constexpr uint32_t kAfterReloadDays = 15;
    constexpr uint32_t kDaysPerGameYear = 245; // March to October

    using Patch = std::function<void(json_t&)>;

    // Patches for the fixture: cash in hand, the own pen's headcount and the objective.
    Patch Cash(double pounds)
    {
        return [pounds](json_t& doc) { doc["finances"]["cash"] = pounds; };
    }

    Patch OwnPen(uint32_t count, const json_t& state = nullptr)
    {
        return [count, state](json_t& doc) {
            auto& entry = doc["pens"][0]["animals"][0];
            entry["count"] = count;
            if (!state.is_null())
                entry["state"] = state;
        };
    }

    Patch Objective(const json_t& objective)
    {
        return [objective](json_t& doc) { doc["scenario"]["objective"] = objective; };
    }

    Patch Vets(uint32_t vets)
    {
        return [vets](json_t& doc) { doc["staff"]["vets"] = vets; };
    }

    size_t CountStaff(StaffType type)
    {
        size_t count = 0;
        for (const auto* staff : EntityList<Staff>())
            count += staff->assignedStaffType == type ? 1 : 0;
        return count;
    }

    const Enclosure* EnclosureAt(const GameState_t& gameState, const TileCoordsXY& tile)
    {
        auto& registry = GetZooState(const_cast<GameState_t&>(gameState)).enclosures;
        const auto id = registry.findByTile(tile);
        if (!id)
            return nullptr;
        const auto& all = registry.all();
        const auto it = std::find_if(all.begin(), all.end(), [&](const Enclosure& e) { return e.id == *id; });
        return it == all.end() ? nullptr : &*it;
    }

    // Every enclosure but the fixture's own.
    std::vector<const Enclosure*> NewEnclosures(const GameState_t& gameState)
    {
        const auto* own = EnclosureAt(gameState, kOwnPenTile);
        std::vector<const Enclosure*> out;
        for (const auto& enclosure : GetZooState(const_cast<GameState_t&>(gameState)).enclosures.all())
            if (&enclosure != own && !enclosure.tiles.empty())
                out.push_back(&enclosure);
        return out;
    }

    std::vector<const Animal*> AnimalsIn(const Enclosure& enclosure)
    {
        std::vector<const Animal*> out;
        for (const auto* animal : EntityList<Animal>())
            if (animal->enclosure == enclosure.id)
                out.push_back(animal);
        return out;
    }

    const AnimalObject* SpeciesOf(const Animal& animal)
    {
        return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
    }

    // The snapshot the stats report plus the RNG state, as one comparable string.
    std::string StateDump(GameState_t& gameState)
    {
        ZooSimResult result;
        result.final = CaptureZooSimSnapshot(gameState);
        auto json = ZooSimStatsToJson(result);
        json["rng"] = gameState.scenarioRand.state().s0;
        return json.dump();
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

    // The path tiles on the park's own land joined to its entrance, found tile by tile from the entrance's neighbours.
    std::set<std::pair<int32_t, int32_t>> InParkPaths(const GameState_t& gameState)
    {
        const auto isOwnedPath = [](const TileCoordsXY& tile) {
            const auto* surface = MapGetSurfaceElementAt(tile);
            return surface != nullptr && surface->hasOwnership(OwnershipFlag::landOwned)
                && TileElementsView<PathElement>(tile).begin() != TileElementsView<PathElement>(tile).end();
        };
        constexpr std::array<TileCoordsXY, 4> kSteps{ { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } } };
        std::set<std::pair<int32_t, int32_t>> seen;
        std::vector<TileCoordsXY> frontier;
        for (const auto& entrance : gameState.park.entrances)
        {
            const TileCoordsXY at{ CoordsXY{ entrance.x, entrance.y } };
            for (const auto& step : kSteps)
                frontier.push_back({ at.x + step.x, at.y + step.y });
        }
        while (!frontier.empty())
        {
            const auto tile = frontier.back();
            frontier.pop_back();
            if (!isOwnedPath(tile) || !seen.insert({ tile.x, tile.y }).second)
                continue;
            for (const auto& step : kSteps)
                frontier.push_back({ tile.x + step.x, tile.y + step.y });
        }
        return seen;
    }

    // Every pen the player built opens only onto the entrance's own path network: guests and keepers can reach it.
    void ExpectGatesInPark(const GameState_t& gameState)
    {
        const auto inPark = InParkPaths(gameState);
        for (const auto* pen : NewEnclosures(gameState))
        {
            EXPECT_FALSE(pen->gates.empty()) << "a pen with no gate onto a path";
            for (const auto& gate : pen->gates)
                EXPECT_TRUE(inPark.contains({ gate.pathTile.x, gate.pathTile.y }))
                    << "a gate faces " << gate.pathTile.x << "," << gate.pathTile.y << ", off the entrance's path network";
        }
    }

    bool LongTestsEnabled()
    {
        const char* value = std::getenv("ZOO_LONG_TESTS");
        return value != nullptr && std::string_view(value) == "1";
    }
} // namespace

class ZooGenericPlayer : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        fs::remove_all(scratch());
        fs::create_directories(scratch());
    }

    void TearDown() override
    {
        fs::remove_all(scratch());
        ZooTestFixture::TearDown();
    }

    static fs::path scratch()
    {
        return fs::temp_directory_path() / "zoo-m31-generic-player";
    }

    // The fixture with `patches` applied, built and saved as a park; returns its path.
    std::string writePark(const std::vector<Patch>& patches = {})
    {
        std::ifstream in(std::string(ZOO_TEST_DATA_DIR) + "/layouts/generic-plot.json");
        auto doc = json_t::parse(in);
        for (const auto& patch : patches)
            patch(doc);
        const auto layoutPath = (scratch() / "generic-plot.json").string();
        std::ofstream(layoutPath) << doc.dump(2);
        const auto parkPath = (scratch() / "generic-plot.park").string();
        const auto errors = Layout::WriteLayoutPark(*context, layoutPath, parkPath);
        EXPECT_TRUE(errors.empty()) << (errors.empty() ? "" : errors.front().path + ": " + errors.front().message);
        return parkPath;
    }

    ZooSimResult run(const std::string& park, uint32_t days, uint64_t seed = 1, std::optional<std::string> savePark = {})
    {
        ZooSimConfig config;
        config.source = park;
        config.asScenario = true;
        config.days = days;
        config.seed = seed;
        config.check = true;
        config.playerLookup = FindScenarioPlayer;
        config.overrides = { { "player", "generic" } };
        config.savePark = std::move(savePark);
        auto result = RunZooSim(*context, config);
        EXPECT_TRUE(result.success) << result.error;
        EXPECT_EQ(result.violationCount, 0u) << (result.violations.empty() ? "" : result.violations.front());
        return result;
    }
};

// With its own pen full and the cash for another, the player builds one: a fenced pen on owned land with a gate onto the
// path, stocked. Short of the cash it builds nothing.
TEST_F(ZooGenericPlayer, BuildsAPenBesidePathWhenAffordable)
{
    run(writePark({ OwnPen(kFullOwnPen) }), kFewDays);
    const auto built = NewEnclosures(gameState());
    ASSERT_EQ(built.size(), 1u);
    const auto& pen = *built.front();
    EXPECT_FALSE(pen.gates.empty()) << "no gate onto a path";
    ExpectGatesInPark(gameState());
    for (const auto& tile : pen.tiles)
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        ASSERT_NE(surface, nullptr);
        EXPECT_TRUE(surface->hasOwnership(OwnershipFlag::landOwned)) << tile.x << "," << tile.y;
    }
    EXPECT_FALSE(AnimalsIn(pen).empty());

    run(writePark({ OwnPen(kFullOwnPen), Cash(500.00) }), kFewDays);
    EXPECT_TRUE(NewEnclosures(gameState()).empty());
}

// The player spends what it has, a pen and animals, and never goes below zero or borrows.
TEST_F(ZooGenericPlayer, NeverGoesBelowZeroCash)
{
    const auto result = run(writePark({ Cash(2500.00) }), kCashDays);
    for (const auto& sample : result.daily)
        EXPECT_GE(sample.cash, 0) << "day " << sample.day;
    EXPECT_EQ(gameState().park.bankLoan, 0);
    EXPECT_LT(result.final.cash, 2500.00_GBP) << "the player bought nothing";
    EXPECT_GT(result.final.animals.size(), 2u) << "the player bought no animal";
    ExpectGatesInPark(gameState());
}

// A park with one vet and six ill animals gets a second vet on the first day.
TEST_F(ZooGenericPlayer, HiresVetForIllAnimal)
{
    run(writePark({ Vets(1), OwnPen(kFullOwnPen, { { "ill", kFullOwnPen } }) }), 1);
    EXPECT_GE(CountStaff(StaffType::vet), 2u);
}

// With a births objective each pen the player builds holds a breeding pair, a female and a male of one breeding species.
TEST_F(ZooGenericPlayer, BuysABreedingPairForBirthsBy)
{
    run(writePark({ OwnPen(kFullOwnPen), Objective({ { "kind", "birthsBy" }, { "year", 2 }, { "target", 6 } }) }),
        kFewDays);
    const auto built = NewEnclosures(gameState());
    ASSERT_FALSE(built.empty());
    ExpectGatesInPark(gameState());
    for (const auto* pen : built)
    {
        const auto animals = AnimalsIn(*pen);
        ASSERT_EQ(animals.size(), 2u);
        EXPECT_EQ(animals[0]->speciesIndex, animals[1]->speciesIndex);
        EXPECT_NE(animals[0]->sex, animals[1]->sex);
        const auto* species = SpeciesOf(*animals[0]);
        ASSERT_NE(species, nullptr);
        EXPECT_TRUE(species->getSpecies().lifecycle.has_value());
    }
}

// The run is deterministic, and a save and reload after the player has built continues identically.
TEST_F(ZooGenericPlayer, RunIsDeterministicAndSurvivesReload)
{
    const auto park = writePark({ OwnPen(kFullOwnPen) });
    const auto first = run(park, kReloadDay);
    const auto again = run(park, kReloadDay);
    EXPECT_EQ(ZooSimStatsToString(first), ZooSimStatsToString(again));
    ASSERT_FALSE(NewEnclosures(gameState()).empty()) << "the player built nothing to reload";
    ExpectGatesInPark(gameState());

    const auto savePath = (scratch() / "day20.park").string();
    run(park, kReloadDay, 1, savePath);
    TickDays(gameState(), kAfterReloadDays);
    const auto continued = StateDump(gameState());
    ASSERT_TRUE(context->LoadParkFromFile(savePath));
    TickDays(gameState(), kAfterReloadDays);
    EXPECT_EQ(StateDump(gameState()), continued);
}

// D-3800: the generic player wins the beginner starter as its own competent player does, by the deadline. Prints the
// day it won and the run's CPU seconds.
class ZooGenericPlayerLong : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        if (!LongTestsEnabled())
            GTEST_SKIP() << "the generic player's Duckweed run needs ZOO_LONG_TESTS=1";
        ZooTestFixture::SetUp();
    }

    void TearDown() override
    {
        if (context)
            ZooTestFixture::TearDown();
    }
};

TEST_F(ZooGenericPlayerLong, WinsDuckweedCommon)
{
    constexpr uint32_t kYears = 2;
    ZooSimConfig config;
    config.source = std::string(ZOO_SOURCE_DATA_DIR) + "/scenarios/duckweed-common.park";
    config.asScenario = true;
    config.days = kDaysPerGameYear * kYears;
    config.seed = 1;
    config.check = true;
    config.playerLookup = FindScenarioPlayer;
    config.overrides = { { "player", "generic" }, { "earlyCompletion", "1" } };
    const auto start = std::clock();
    const auto result = RunZooSim(*context, config);
    const auto cpuSeconds = static_cast<double>(std::clock() - start) / CLOCKS_PER_SEC;
    ASSERT_TRUE(result.success) << result.error;
    std::printf(
        "[ duckweed-common generic ] won on day %d, %.1f s CPU for %u days\n",
        result.final.objective.completedDay ? static_cast<int>(*result.final.objective.completedDay) : -1, cpuSeconds,
        config.days);
    EXPECT_EQ(result.final.objective.status, "success");
    EXPECT_EQ(result.violationCount, 0u) << (result.violations.empty() ? "" : result.violations.front());
    for (const auto& sample : result.daily)
        ASSERT_GE(sample.cash, 0) << "day " << sample.day;
}
