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

#include "LayoutReachability.h"
#include "ZooParkChunks.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/localisation/Language.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/scenario/ScenarioCategory.h>
#include <openrct2/scenario/ScenarioRepository.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <openrct2/zoo/research/AnimalResearch.h>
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
    // `welfare`).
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

// D-3800: every path is connected. From inside the entrance (z-aware: a ramp or a deck counts only where its heights meet)
// a guest reaches every pen gate, and every path element on the map is reached from the entrance, inside it or on the
// approach outside it where guests spawn.
TEST_P(ZooScenarioPack, EveryPathAndPenGateConnectsToTheEntrance)
{
    const auto parsed = ParseLayoutFile(layoutPath());
    ASSERT_TRUE(parsed.errors.empty()) << Describe(id() + ".json", parsed.errors);
    ASSERT_TRUE(context->LoadParkFromFile(committedPark(), false, true));
    const auto& layout = parsed.layout;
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
        EXPECT_TRUE(inPark.contains({ front.x, front.y })) << "no walk from the entrance reaches the pen gate at "
                                                             << pen.gate->tile.x << "," << pen.gate->tile.y;
    }

    auto reached = ReachableFrom(inside.front());
    if (!outside.empty())
        reached.merge(ReachableFrom(outside.front()));
    const auto& size = gameState().mapSize;
    size_t paths = 0;
    for (int32_t y = 0; y < size.y; y++)
        for (int32_t x = 0; x < size.x; x++)
            for (const auto& node : PathNodesAt({ x, y }))
            {
                paths++;
                EXPECT_TRUE(reached.contains(node)) << "the path at " << x << "," << y << " (height " << node.baseHeight
                                                    << ") is cut off from the entrance";
            }
    EXPECT_GT(paths, 0u);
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
