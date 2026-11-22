/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <set>
#include <gtest/gtest.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalRemoveAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/guest/EnclosureAttractionProvider.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/welfare/DungLevel.h>

#include <algorithm>
#include <filesystem>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// M5 dung (D-1408): animals foul their pen, which costs habitat welfare and guest view satisfaction.
TEST(ZooDungLevel, PenaltyGrowsWithPilesPerTileUpToACap)
{
    EXPECT_EQ(DungPenalty(0, 25), 0);
    EXPECT_GT(DungPenalty(2, 25), DungPenalty(1, 25));
    EXPECT_GT(DungPenalty(1, 9), DungPenalty(1, 25));
    EXPECT_EQ(DungPenalty(1000, 25), kMaxDungPenalty);
    EXPECT_EQ(DungPenalty(5, 0), kMaxDungPenalty);
}

TEST(ZooDungLevel, DirtyPensAreLessSatisfyingToView)
{
    EnclosureAudience clean{ 3, 3 * 40, 3 * 220 };
    auto dirty = clean;
    dirty.dungPenalty = 64;
    EXPECT_LT(ViewSatisfaction(dirty), ViewSatisfaction(clean));
    EXPECT_GT(ViewSatisfaction(clean), 0);
}

TEST(ZooDungLevel, EachAnimalDropsOncePerInterval)
{
    uint32_t drops = 0;
    for (uint32_t tick = 0; tick < 3 * kDungIntervalTicks; tick++)
        drops += IsDungTick(tick, EntityId::FromUnderlying(7)) ? 1 : 0;
    EXPECT_EQ(drops, 3u);
    EXPECT_NE(kDungIntervalTicks, 0u);
}

class ZooDung : public ZooTestFixture
{
protected:
    void build(std::string_view name, uint32_t keepers)
    {
        const auto* scenario = FindScriptedScenario(name);
        ASSERT_NE(scenario, nullptr);
        auto options = scenario->defaults;
        options.keepers = keepers;
        seed();
        const auto built = scenario->build(gameState(), *context, options);
        ASSERT_TRUE(built.success) << built.error;
        tick(1);
    }

    static size_t DungCount()
    {
        size_t count = 0;
        for ([[maybe_unused]] auto* dung : EntityList<Dung>())
            count++;
        return count;
    }
};

TEST_F(ZooDung, HousedAnimalsFoulTheirPenUpToOnePilePerTile)
{
    build("m5-meerkat", 0);
    const auto& zoo = GetZooState(gameState());
    ASSERT_EQ(zoo.enclosures.all().size(), 1u);
    const auto penTiles = zoo.enclosures.all().front().tiles;

    tick(2 * kDungIntervalTicks);
    EXPECT_GE(DungCount(), 4u); // 4 meerkats, at least one interval each
    for (const auto* dung : EntityList<Dung>())
        EXPECT_TRUE(std::binary_search(
            penTiles.begin(), penTiles.end(), TileCoordsXY{ CoordsXY{ dung->x, dung->y } }, TileOrder{}));

    tick(static_cast<uint32_t>(penTiles.size()) * kDungIntervalTicks / 4 + kDungIntervalTicks);
    EXPECT_EQ(DungCount(), penTiles.size());
}

TEST_F(ZooDung, DungDragsTheHabitatNeedDown)
{
    build("m5-capybara", 0);
    tick(12 * kDungIntervalTicks);
    ASSERT_GT(DungCount(), 0u);
    for (const auto* animal : EntityList<Animal>())
        EXPECT_LT(animal->habitat, 255);
}

class ZooDungImage : public ZooTestFixture
{
};

TEST_F(ZooDungImage, EverySpeciesHasADungImageAfterItsFrames)
{
    // The swimmers that gained their swim frames after their land frames: the capybara (D-3610), the elephant (D-3651), the
    // tiger and the polar bear (D-3654).
    const std::set<std::string_view> kSwimsAfterThePile{
        "zoo.animal.capybara", "zoo.animal.elephant", "zoo.animal.tiger", "zoo.animal.polar_bear", "zoo.animal.hippo",
        "zoo.animal.nile_crocodile" };
    for (const auto id : kSpeciesObjectIds)
    {
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), true);
        ASSERT_NE(object, nullptr) << id;
        const auto& species = static_cast<AnimalObject*>(object.get())->getSpecies();
        ASSERT_TRUE(species.dungImage.has_value()) << id;
        const auto& animal = *static_cast<AnimalObject*>(object.get());
        if (id == "zoo.animal.capybara")
        {
            // D-3610: after its land frames; the swim frames it gained later follow the pile (D-2010)
            EXPECT_EQ(*species.dungImage, 2u * (8 + 4 + 6) * AnimalObject::kNumViews);
        }
        if (kSwimsAfterThePile.contains(id))
        {
            // The pile sits after the land frames and the swim frames follow it, so the land frames' ids never moved.
            EXPECT_EQ(animal.getRelativeImage(AnimalAnimation::swim, 0, 0), *species.dungImage + 1) << id;
            continue;
        }
        EXPECT_EQ(*species.dungImage, animal.getRequiredImageCount()) << id;
    }
}

TEST_F(ZooDungImage, AnOutOfRangeOrMistypedDungImageIsIgnored)
{
    for (const auto& value : { json_t(9999), json_t("dung"), json_t(-1) })
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(kCapybaraObjectId));
        root["properties"]["dungImage"] = value;
        const auto dir = std::filesystem::temp_directory_path() / "zoo-dung-image";
        std::filesystem::create_directories(dir);
        Json::WriteToFile((dir / "object.json").string(), root);
        std::filesystem::create_directories(dir / "images");
        for (const auto& entry : std::filesystem::directory_iterator(
                 std::filesystem::path(CommittedObjectJsonPath(kCapybaraObjectId)).parent_path() / "images"))
            std::filesystem::copy_file(
                entry.path(), dir / "images" / entry.path().filename(), std::filesystem::copy_options::overwrite_existing);
        auto object = ObjectFactory::CreateObjectFromJsonFile((dir / "object.json").string(), true);
        std::filesystem::remove_all(dir);
        ASSERT_NE(object, nullptr);
        EXPECT_FALSE(static_cast<AnimalObject*>(object.get())->getSpecies().dungImage.has_value()) << value.dump();
    }
}

// Review P1: a pen that dissolves (last animal sold) or shrinks (fence moved) must not leave piles
// nobody can clean and the park cap doesn't see.
TEST_F(ZooDung, StrayDungIsClearedWhenThePenDissolves)
{
    build("m5-capybara", 0);
    tick(3 * kDungIntervalTicks);
    ASSERT_GT(DungCount(), 0u);

    std::vector<EntityId> animals;
    for (const auto* animal : EntityList<Animal>())
        animals.push_back(animal->id);
    for (const auto id : animals)
    {
        const AnimalRemoveAction remove(id);
        gInUpdateCode = true;
        const auto result = GameActions::Execute(&remove, gameState());
        gInUpdateCode = false;
        ASSERT_EQ(result.error, GameActions::Status::ok);
    }
    tick(1);
    ASSERT_TRUE(GetZooState(gameState()).enclosures.all().empty());
    EXPECT_EQ(DungCount(), 0u);
}
