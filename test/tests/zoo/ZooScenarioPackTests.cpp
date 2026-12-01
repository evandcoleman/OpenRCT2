/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M31 S8 (D-3796, D-3809): the scenario pack. Each recipe in data/zoo/recipes ships as a layout (data/zoo/fictional, from
// tools/zoo-layout/make_fictional.py) and a park (data/zoo/scenarios, from `openrct2-cli zoo buildpark`); build_pack.sh
// chains the two. These pins hold the shipped park to its layout, and the loaded scenario to its recipe: name, tier,
// finances, objective and research. The Python side (tools/zoo-layout/tests) holds the layout to its recipe.
// M31 S9 (D-3800): ZooScenarioPackLong, behind ZOO_LONG_TESTS, plays each shipped scenario with the generic player.

#include "LayoutReachability.h"
#include "ZooParkChunks.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <map>
#include <set>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/interface/Viewport.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/scenario/ScenarioCategory.h>
#include <openrct2/scenario/ScenarioRepository.h>
#include <openrct2/management/Research.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumState.h>
#include <openrct2/zoo/aquarium/HouseResearch.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <openrct2/zoo/scenario/GenericPlayer.h>
#include <openrct2/zoo/scenario/ZooObjectives.h>
#include <string>
#include <unistd.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    const std::string kSourceData = ZOO_SOURCE_DATA_DIR;

    // The recipe ids in data/zoo/recipes, sorted.
    std::vector<std::string> RecipeIds()
    {
        std::vector<std::string> ids;
        for (const auto& entry : fs::directory_iterator(kSourceData + "/recipes"))
            if (entry.path().extension() == ".json")
                ids.push_back(entry.path().stem().string());
        std::sort(ids.begin(), ids.end());
        return ids;
    }

    // The S5 fixture layouts (test/tests/testdata/zoo/layouts/pack), one per terrain style and level.
    std::vector<fs::path> FixtureLayouts()
    {
        std::vector<fs::path> paths;
        for (const auto& entry : fs::directory_iterator(std::string(ZOO_TEST_DATA_DIR) + "/layouts/pack"))
            if (entry.path().extension() == ".json")
                paths.push_back(entry.path());
        std::sort(paths.begin(), paths.end());
        return paths;
    }


    // M31 S10: where a layout park opens. The saved view is the screen position at the middle of the main view, so it is
    // compared in screen space with the entrance tile as the view would project it (rotation 0, the tile's ground height).
    constexpr int32_t kOpeningViewToleranceTiles = 3;

    void ExpectOpensOnTheEntrance(const GameState_t& gs, const TileCoordsXY& entrance)
    {
        const auto* surface = MapGetSurfaceElementAt(entrance);
        ASSERT_NE(surface, nullptr);
        const auto centre = entrance.toCoordsXY().toTileCentre();
        const auto expected = Translate3DTo2DWithZ(gs.savedViewRotation, { centre, surface->getBaseZ() });
        const auto tolerance = kOpeningViewToleranceTiles * kCoordsXYStep;
        EXPECT_LE(std::abs(gs.savedView.x - expected.x), tolerance) << "the saved view is off the entrance sideways";
        EXPECT_LE(std::abs(gs.savedView.y - expected.y), tolerance) << "the saved view is off the entrance vertically";
    }

    std::string Describe(const std::string& file, const std::vector<LayoutError>& errors)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + FormatLayoutError(file, error);
        return text;
    }

    std::string ScratchPark(const std::string& stem)
    {
        return (fs::temp_directory_path() / ("zoo-pack-" + stem + "-" + std::to_string(::getpid()) + ".park")).string();
    }

    Scenario::Category CategoryOf(const std::string& tier)
    {
        if (tier == "beginner")
            return Scenario::Category::beginner;
        if (tier == "challenging")
            return Scenario::Category::challenging;
        if (tier == "expert")
            return Scenario::Category::expert;
        ADD_FAILURE() << "unknown tier " << tier;
        return Scenario::Category::other;
    }

    // The recipe's objective as the loader would set it (LayoutParse.cpp ParseObjective: birthsBy's `housed` rides in
    // `welfare`; requiredKind rides as the exhibit kind).
    ZooObjectiveSpec ObjectiveOf(const json_t& objective)
    {
        const auto kind = objective["kind"].get<std::string>();
        ZooObjectiveSpec spec{};
        spec.kind = kind == "animalsBy" ? ZooObjectiveKind::animalsBy
            : kind == "speciesCount"    ? ZooObjectiveKind::speciesCount
            : kind == "avgWelfareBy"    ? ZooObjectiveKind::avgWelfareBy
            : kind == "birthsBy"        ? ZooObjectiveKind::birthsBy
                                        : ZooObjectiveKind::none;
        spec.year = objective["year"].get<uint8_t>();
        spec.target = objective["target"].get<uint16_t>();
        if (objective.contains("welfare"))
            spec.welfare = objective["welfare"].get<uint8_t>();
        if (objective.contains("housed"))
            spec.welfare = objective["housed"].get<uint8_t>();
        if (objective.contains("requiredKind"))
        {
            const auto required = objective["requiredKind"].get<std::string>();
            spec.requiredKind = required == "pen" ? ExhibitKind::pen
                : required == "water"             ? ExhibitKind::water
                : required == "aviary"            ? ExhibitKind::aviary
                                                  : ExhibitKind::tank;
        }
        return spec;
    }

    money64 MoneyOf(const json_t& pounds)
    {
        return static_cast<money64>(std::llround(pounds.get<double>() * 10));
    }

    // Every animal object in data/zoo/objects.
    std::vector<std::string> SpeciesCatalog()
    {
        std::vector<std::string> ids;
        for (const auto& entry : fs::directory_iterator(kSourceData + "/objects"))
            if (const auto name = entry.path().filename().string(); name.starts_with("zoo.animal."))
                ids.push_back(name);
        std::sort(ids.begin(), ids.end());
        return ids;
    }

    TileCoordsXY Across(const TileCoordsXY& tile, Direction edge)
    {
        constexpr TileCoordsXY kStep[4] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };
        return { tile.x + kStep[edge].x, tile.y + kStep[edge].y };
    }

    ObjectEntryIndex SpeciesIndex(const std::string& id)
    {
        return GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(id);
    }

    // D-3800: every path is connected, on the map now loaded. From inside the entrance (z-aware: a ramp or a deck counts
    // only where its heights meet) a guest reaches every pen gate, and every path element is reached from the entrance,
    // inside it or on the approach outside it where guests spawn.
    void ExpectEveryPathConnected(const ParkLayout& layout)
    {
        ASSERT_EQ(layout.entrances.size(), 1u);
        const auto& entrance = layout.entrances.front();
        const auto inside = PathNodesAt(Across(entrance.tile, entrance.facing));
        const auto outside = PathNodesAt(Across(entrance.tile, static_cast<Direction>((entrance.facing + 2) % 4)));
        ASSERT_FALSE(inside.empty());

        const auto inPark = ReachableTiles(Across(entrance.tile, entrance.facing));
        for (const auto& pen : layout.pens)
        {
            ASSERT_TRUE(pen.gate.has_value());
            const auto front = Across(pen.gate->tile, pen.gate->edge);
            EXPECT_TRUE(inPark.contains({ front.x, front.y }))
                << "no walk from the entrance reaches the pen gate at " << pen.gate->tile.x << "," << pen.gate->tile.y;
        }

        auto reached = ReachableFrom(inside.front());
        if (!outside.empty())
            reached.merge(ReachableFrom(outside.front()));
        const auto& size = getGameState().mapSize;
        size_t paths = 0;
        for (int32_t y = 0; y < size.y; y++)
            for (int32_t x = 0; x < size.x; x++)
                for (const auto& node : PathNodesAt({ x, y }))
                {
                    paths++;
                    EXPECT_TRUE(reached.contains(node)) << "the path at " << x << "," << y << " (height "
                                                        << node.baseHeight << ") is cut off from the entrance";
                }
        EXPECT_GT(paths, 0u);
    }
} // namespace

class ZooScenarioPack : public ZooTestFixture, public testing::WithParamInterface<std::string>
{
protected:
    std::string id() const
    {
        return GetParam();
    }

    json_t recipe() const
    {
        return Json::ReadFromFile(kSourceData + "/recipes/" + id() + ".json");
    }

    std::string layoutPath() const
    {
        return kSourceData + "/fictional/" + id() + ".json";
    }

    std::string committedPark() const
    {
        return kSourceData + "/scenarios/" + id() + ".park";
    }

    const ScenarioIndexEntry* listed()
    {
        auto* repository = GetScenarioRepository();
        if (repository == nullptr)
            return nullptr;
        repository->Scan(LANGUAGE_ENGLISH_UK);
        const ScenarioIndexEntry* found = nullptr;
        for (size_t i = 0; i < repository->GetCount(); i++)
            if (const auto* entry = repository->GetByIndex(i);
                Scenario::IsZooScenarioPath(entry->Path) && entry->Path.ends_with("/" + id() + ".park"))
                found = entry;
        return found;
    }
};

TEST_P(ZooScenarioPack, ShippedParkMatchesTheBuilder)
{
    const auto freshPath = ScratchPark(id());
    const auto errors = WriteLayoutPark(*context, layoutPath(), freshPath);
    ASSERT_TRUE(errors.empty()) << Describe(id() + ".json", errors);
    {
        FileStream fresh(freshPath, FileMode::open);
        FileStream committed(committedPark(), FileMode::open);
        ExpectSameParkChunks(
            ParkChunks(fresh), ParkChunks(committed), id(), "regenerate with `tools/zoo-layout/build_pack.sh --all`");
    }
    fs::remove(freshPath);
}

// The installed scenario list (`cmake --install build`) shows the park by its recipe's name, under its tier.
TEST_P(ZooScenarioPack, ListedWithItsTier)
{
    const auto data = recipe();
    const auto* entry = listed();
    ASSERT_NE(entry, nullptr) << id() << ".park not listed (is `cmake --install build` up to date?)";
    EXPECT_EQ(entry->Name, data["name"].get<std::string>());
    EXPECT_EQ(entry->Category, CategoryOf(data["tier"].get<std::string>()));
    EXPECT_EQ(entry->ObjectiveType, Scenario::ObjectiveType::module);
}

TEST_P(ZooScenarioPack, LoadsWithItsFinancesAndObjective)
{
    const auto data = recipe();
    ASSERT_TRUE(context->LoadParkFromFile(committedPark(), false, true));
    const auto& gs = gameState();
    EXPECT_EQ(gs.scenarioOptions.name, data["name"].get<std::string>());
    EXPECT_EQ(gs.scenarioOptions.details, data["blurb"].get<std::string>());
    EXPECT_EQ(gs.scenarioOptions.category, CategoryOf(data["tier"].get<std::string>()));
    EXPECT_EQ(ZooObjectiveFromObjective(gs.scenarioOptions.objective), ObjectiveOf(data["objective"]));
    EXPECT_EQ(gs.mapSize.x, data["size"].get<int32_t>());

    const auto& money = data["money"];
    EXPECT_EQ(gs.park.cash, MoneyOf(money["cash"]));
    EXPECT_EQ(gs.park.bankLoan, MoneyOf(money["loan"]));
    EXPECT_EQ(gs.park.maxBankLoan, MoneyOf(money["maxLoan"]));

    for (const auto& species : data["species"])
        EXPECT_TRUE(IsSpeciesResearched(gs, SpeciesIndex(species.get<std::string>()))) << species;
    for (const auto& step : data["research"])
        if (step.contains("animals"))
            for (const auto& species : step["animals"])
                EXPECT_FALSE(IsSpeciesResearched(gs, SpeciesIndex(species.get<std::string>()))) << species;
}

// D-3796: a recipe sets the species on offer and the research list. At load the species a player can buy are exactly the
// recipe's, the species research can bring are exactly its research list's, and no other animal is loaded at all (as a
// starter's `absent` species, D-3637: neither bought nor researched).
TEST_P(ZooScenarioPack, OnlyTheRecipeSpeciesAreOnOfferAndOnlyItsResearchCanBeResearched)
{
    const auto data = recipe();
    std::set<std::string> species;
    for (const auto& id : data["species"])
        species.insert(id.get<std::string>());
    std::set<std::string> research;
    for (const auto& step : data["research"])
        if (step.contains("animals"))
            for (const auto& id : step["animals"])
                research.insert(id.get<std::string>());

    ASSERT_TRUE(context->LoadParkFromFile(committedPark(), false, true));
    const auto& gs = gameState();
    std::set<std::string> buyable;
    std::set<std::string> researchable;
    for (const auto& id : SpeciesCatalog())
    {
        const auto index = SpeciesIndex(id);
        if (index == kObjectEntryIndexNull)
            continue;
        (IsSpeciesResearched(gs, index) ? buyable : researchable).insert(id);
    }
    EXPECT_EQ(buyable, species);
    EXPECT_EQ(researchable, research);
}

// D-3822: the houses follow the same rule. A house the layout prebuilds starts invented; every other house that can hold a
// recipe or research species (HouseResearch.h) is researched, just before the first species it can house; the rest are not
// in the park's research at all.
TEST_P(ZooScenarioPack, HousesAreInventedWhenPrebuiltAndResearchedBeforeTheirFirstSpecies)
{
    const auto data = recipe();
    std::set<std::string> starting;
    for (const auto& id : data["species"])
        starting.insert(id.get<std::string>());
    std::vector<std::string> researchSpecies;
    for (const auto& step : data["research"])
        if (step.contains("animals"))
            for (const auto& id : step["animals"])
                researchSpecies.push_back(id.get<std::string>());
    const auto parsed = ParseLayoutFile(layoutPath());
    ASSERT_TRUE(parsed.errors.empty()) << Describe(id() + ".json", parsed.errors);
    std::set<std::string> prebuilt;
    for (const auto& house : parsed.layout.houses)
        prebuilt.insert(house.object);

    ASSERT_TRUE(context->LoadParkFromFile(committedPark(), false, true));
    auto& objects = context->GetObjectManager();
    std::map<ObjectEntryIndex, std::string> speciesIds;
    for (const auto& id : SpeciesCatalog())
        if (const auto index = SpeciesIndex(id); index != kObjectEntryIndexNull)
            speciesIds[index] = id;
    std::map<ObjectEntryIndex, std::string> houseIds;
    for (const auto& step : kHouseResearchOrder)
        if (const auto index = objects.GetLoadedObjectEntryIndex(step.house); index != kObjectEntryIndexNull)
            houseIds[index] = std::string(step.house);
    std::vector<std::string> pending; // the uninvented research, houses and species in list order
    for (const auto& item : gameState().researchItemsUninvented)
    {
        const auto& names = item.type == Research::EntryType::animal ? speciesIds : houseIds;
        if (item.type != Research::EntryType::scenery && names.count(item.entryIndex) != 0)
            pending.push_back(names.at(item.entryIndex));
    }
    for (const auto& step : kHouseResearchOrder)
    {
        const std::string house(step.house);
        const auto entry = objects.GetLoadedObjectEntryIndex(step.house);
        const auto position = std::find(pending.begin(), pending.end(), house);
        auto first = pending.end();
        bool holdsStarting = false;
        for (const auto species : step.species)
        {
            holdsStarting |= starting.count(std::string(species)) != 0;
            first = std::min(first, std::find(pending.begin(), pending.end(), std::string(species)));
        }
        const bool eligible = holdsStarting || first != pending.end();
        if (prebuilt.count(house) != 0)
        {
            ASSERT_NE(entry, kObjectEntryIndexNull) << house << " is built, so loaded";
            EXPECT_TRUE(RideEntryIsInvented(entry)) << house << " is prebuilt: invented at load";
            EXPECT_EQ(position, pending.end()) << house << " is not also researched";
        }
        else if (!eligible)
        {
            EXPECT_EQ(position, pending.end()) << house << " has no species here: not researched";
        }
        else
        {
            ASSERT_NE(position, pending.end()) << house << " can hold a recipe or research species: researched";
            EXPECT_FALSE(RideEntryIsInvented(entry)) << house;
            const auto limit = holdsStarting ? std::find_if(pending.begin(), pending.end(), [&](const std::string& id) {
                return id.rfind("zoo.animal.", 0) == 0;
            }) : first;
            EXPECT_TRUE(std::all_of(position, limit, [](const std::string& id) { return id.rfind("zoo.ride.house_", 0) == 0; }))
                << house << " is not just before its first species";
        }
    }
}

// D-3824: Kelp Point is a working park whose recipe species include tank animals, so it prebuilds one aquarium, and the
// aquarium opens stocked: each tank the layout shows is there with exactly the layout's species and counts.
TEST_P(ZooScenarioPack, KelpPointPrebuildsAStockedAquarium)
{
    if (id() != "kelp-point")
        GTEST_SKIP() << "only Kelp Point is the aquarium scenario";
    const auto parsed = ParseLayoutFile(layoutPath());
    ASSERT_TRUE(parsed.errors.empty()) << Describe(id() + ".json", parsed.errors);
    std::vector<const LayoutHouse*> aquariums;
    for (const auto& house : parsed.layout.houses)
        if (house.object == "zoo.ride.aquarium")
            aquariums.push_back(&house);
    ASSERT_EQ(aquariums.size(), 1u) << "one prebuilt aquarium";
    const auto& displays = aquariums.front()->displays;
    ASSERT_FALSE(displays.empty()) << "the aquarium has tanks";

    ASSERT_TRUE(context->LoadParkFromFile(committedPark(), false, true));
    const auto& records = GetZooState(gameState()).aquariums.aquariums;
    ASSERT_EQ(records.size(), 1u) << "the loaded park has one aquarium record";
    const auto& tanks = records.front().tanks;
    ASSERT_EQ(tanks.size(), displays.size());
    for (size_t i = 0; i < displays.size(); i++)
    {
        EXPECT_EQ(tanks[i].kind, displays[i].kind) << "tank " << i;
        ASSERT_FALSE(displays[i].species.empty()) << "tank " << i << " is stocked";
        for (const auto& stocked : displays[i].species)
        {
            const auto index = SpeciesIndex(stocked.species);
            ASSERT_NE(index, kObjectEntryIndexNull) << stocked.species;
            EXPECT_EQ(CountOf(tanks[i], index), stocked.count) << stocked.species << " in tank " << i;
        }
    }
    // The recipe's objective counts a tank species, so some tank species must be on show.
    EXPECT_GE(DistinctSpecies(records.front()), 1u);
}

// D-3800: every path is connected (ExpectEveryPathConnected).
TEST_P(ZooScenarioPack, EveryPathAndPenGateConnectsToTheEntrance)
{
    const auto parsed = ParseLayoutFile(layoutPath());
    ASSERT_TRUE(parsed.errors.empty()) << Describe(id() + ".json", parsed.errors);
    ASSERT_TRUE(context->LoadParkFromFile(committedPark(), false, true));
    ExpectEveryPathConnected(parsed.layout);
}

// M31 S10: a park opens on its zoo, not on the map's north corner (the saved view the builder resets).
TEST_P(ZooScenarioPack, OpensOnTheEntrance)
{
    const auto parsed = ParseLayoutFile(layoutPath());
    ASSERT_TRUE(parsed.errors.empty()) << Describe(id() + ".json", parsed.errors);
    ASSERT_FALSE(parsed.layout.entrances.empty());
    ASSERT_TRUE(context->LoadParkFromFile(committedPark(), false, true));
    ExpectOpensOnTheEntrance(gameState(), parsed.layout.entrances.front().tile);
}

INSTANTIATE_TEST_SUITE_P(
    Recipes, ZooScenarioPack, testing::ValuesIn(RecipeIds()), [](const testing::TestParamInfo<std::string>& info) {
        auto name = info.param;
        std::replace(name.begin(), name.end(), '-', '_');
        return name;
    });

// Every S5 fixture layout, one per terrain style and level, builds in the loader with no error (the generator's output is
// a valid layout whatever the terrain).
class ZooScenarioPackFixtures : public ZooTestFixture
{
};

TEST_F(ZooScenarioPackFixtures, EveryFixtureLayoutBuilds)
{
    const auto layouts = FixtureLayouts();
    ASSERT_FALSE(layouts.empty());
    for (const auto& layout : layouts)
    {
        SCOPED_TRACE(layout.filename().string());
        const auto parkPath = ScratchPark(layout.stem().string());
        const auto errors = WriteLayoutPark(*context, layout.string(), parkPath);
        EXPECT_TRUE(errors.empty()) << Describe(layout.filename().string(), errors);
        EXPECT_TRUE(fs::exists(parkPath));
        fs::remove(parkPath);
    }
}

// The shipped replica park (the Bronx) opens on its entrance too.
TEST_F(ZooScenarioPackFixtures, ReplicaParkOpensOnTheEntrance)
{
    const auto parsed = ParseLayoutFile(kSourceData + "/replica/bronx-v1.json");
    ASSERT_TRUE(parsed.errors.empty()) << Describe("bronx-v1.json", parsed.errors);
    ASSERT_FALSE(parsed.layout.entrances.empty());
    ASSERT_TRUE(context->LoadParkFromFile(kSourceData + "/scenarios/bronx-zoo.park", false, true));
    ExpectOpensOnTheEntrance(gameState(), parsed.layout.entrances.front().tile);
}

// ---- M31 S9 (D-3800): winnability, behind ZOO_LONG_TESTS ----
// One case per (scenario, seed). Beginner and challenging scenarios must win under the generic player by the deadline,
// and not on an opening buy-out (no earlier than kEarliestChallengingWinShare of it for a challenging scenario, or
// kEarliestBeginnerWinShare for a beginner one); expert ones must reach
// 600 per mille of the objective by the deadline (their full win is Evan's playtest). A scenario that starts with animals
// must also run 30 days with no player: no deaths, every animal housed (--check) and every path connected. Each case
// prints its build ms (baking the layout) and its sim ms per day. ZooSimConfig has no early stop (adding one is a harness
// change), so a winning run plays to its deadline; the pack stays inside the plan's CPU budget that way.
namespace
{
    constexpr uint32_t kDaysPerGameYear = 245; // March to October
    constexpr uint32_t kSettleDays = 30;
    constexpr uint32_t kExpertBar = 600; // per mille
    // Orchestrator pacing rule (M31 S8, revised M32): beginner >= 25%, challenging >= 40% of the deadline.
    constexpr double kEarliestChallengingWinShare = 0.4;
    constexpr double kEarliestBeginnerWinShare = 0.25;
    constexpr std::array<uint64_t, 2> kPackSeeds{ 4, 7 };

    bool LongTestsEnabled()
    {
        const char* value = std::getenv("ZOO_LONG_TESTS");
        return value != nullptr && std::string_view(value) == "1";
    }

    struct PackCase
    {
        std::string id;
        uint64_t seed{};
    };

    std::vector<PackCase> PackCases()
    {
        std::vector<PackCase> cases;
        for (const auto& id : RecipeIds())
            for (const auto seed : kPackSeeds)
                cases.push_back({ id, seed });
        return cases;
    }

    double CpuMs(std::clock_t since)
    {
        return 1000.0 * static_cast<double>(std::clock() - since) / CLOCKS_PER_SEC;
    }
} // namespace

class ZooScenarioPackLong : public ZooTestFixture, public testing::WithParamInterface<PackCase>
{
protected:
    void SetUp() override
    {
        if (!LongTestsEnabled())
            GTEST_SKIP() << "the scenario pack's winnability runs need ZOO_LONG_TESTS=1";
        ZooTestFixture::SetUp();
        _recipe = Json::ReadFromFile(kSourceData + "/recipes/" + GetParam().id + ".json");
    }

    void TearDown() override
    {
        if (context)
            ZooTestFixture::TearDown();
    }

    std::string tier() const
    {
        return _recipe["tier"].get<std::string>();
    }

    bool startsWithAnimals() const
    {
        return _recipe["level"].get<std::string>() != "empty";
    }

    uint32_t deadline() const
    {
        return _recipe["objective"]["year"].get<uint32_t>() * kDaysPerGameYear;
    }

    // Bakes the layout (timed, as the build ms) and plays the shipped park as a scenario for `days`.
    ZooSimResult play(uint32_t days, bool withPlayer, bool stopWhenMet = false)
    {
        const auto& [id, seed] = GetParam();
        const auto scratch = ScratchPark(id + "-long");
        const auto buildStart = std::clock();
        const auto errors = WriteLayoutPark(*context, kSourceData + "/fictional/" + id + ".json", scratch);
        const auto buildMs = CpuMs(buildStart);
        fs::remove(scratch);
        EXPECT_TRUE(errors.empty()) << Describe(id + ".json", errors);

        ZooSimConfig config;
        config.source = kSourceData + "/scenarios/" + id + ".park";
        config.asScenario = true;
        config.days = days;
        config.seed = seed;
        config.check = true;
        if (withPlayer)
        {
            config.playerLookup = FindScenarioPlayer;
            config.overrides = { { "player", "generic" }, { "earlyCompletion", "1" } };
            config.stopWhenObjectiveMet = stopWhenMet;
        }
        const auto simStart = std::clock();
        auto result = RunZooSim(*context, config);
        const auto simMs = CpuMs(simStart);
        std::printf(
            "[ pack ] %s seed %llu: build %.0f ms, sim %.1f ms/day over %u days\n", id.c_str(),
            static_cast<unsigned long long>(seed), buildMs, simMs / days, days);
        return result;
    }

private:
    json_t _recipe;
};

TEST_P(ZooScenarioPackLong, WinsUnderGenericPlayer)
{
    if (tier() == "expert")
        GTEST_SKIP() << "an expert scenario is held to ReachesSixtyPercentByDeadline";
    const auto result = play(deadline(), true, true);
    ASSERT_TRUE(result.success) << result.error;
    const auto& objective = result.final.objective;
    const auto won = objective.completedDay.value_or(0);
    std::printf(
        "[ pack ] %s seed %llu: %s on day %u of %u\n", GetParam().id.c_str(),
        static_cast<unsigned long long>(GetParam().seed), objective.status.c_str(), won, deadline());
    EXPECT_EQ(objective.status, "success");
    EXPECT_LE(won, deadline());
    // Orchestrator pacing rule (M31 S8, revised M32): beginner >= 25%, challenging >= 40% of the deadline.
    const auto earliestShare = tier() == "challenging" ? kEarliestChallengingWinShare : kEarliestBeginnerWinShare;
    EXPECT_GE(won, static_cast<uint32_t>(earliestShare * deadline())) << "won on an opening buy-out";
    EXPECT_EQ(result.violationCount, 0u) << (result.violations.empty() ? "" : result.violations.front());
}

TEST_P(ZooScenarioPackLong, ReachesSixtyPercentByDeadline)
{
    if (tier() != "expert")
        GTEST_SKIP() << "a beginner or challenging scenario is held to WinsUnderGenericPlayer";
    const auto result = play(deadline(), true);
    ASSERT_TRUE(result.success) << result.error;
    ASSERT_FALSE(result.daily.empty());
    const auto progress = result.daily.back().objectiveProgress.value_or(0);
    std::printf(
        "[ pack ] %s seed %llu: %u per mille at the deadline (day %u)\n", GetParam().id.c_str(),
        static_cast<unsigned long long>(GetParam().seed), progress, deadline());
    EXPECT_GE(progress, kExpertBar);
    EXPECT_EQ(result.violationCount, 0u) << (result.violations.empty() ? "" : result.violations.front());
}

TEST_P(ZooScenarioPackLong, ThirtyDaysNoDeathsAndConnected)
{
    if (!startsWithAnimals())
        GTEST_SKIP() << "an empty-level scenario starts with no animals";
    const auto result = play(kSettleDays, false);
    ASSERT_TRUE(result.success) << result.error;
    ASSERT_FALSE(result.daily.empty());
    EXPECT_EQ(result.daily.back().deaths, 0u);
    EXPECT_EQ(result.violationCount, 0u) << (result.violations.empty() ? "" : result.violations.front());
    const auto parsed = ParseLayoutFile(kSourceData + "/fictional/" + GetParam().id + ".json");
    ASSERT_TRUE(parsed.errors.empty());
    ExpectEveryPathConnected(parsed.layout);
}

INSTANTIATE_TEST_SUITE_P(
    Recipes, ZooScenarioPackLong, testing::ValuesIn(PackCases()), [](const testing::TestParamInfo<PackCase>& info) {
        auto name = info.param.id + "_seed" + std::to_string(info.param.seed);
        std::replace(name.begin(), name.end(), '-', '_');
        return name;
    });
