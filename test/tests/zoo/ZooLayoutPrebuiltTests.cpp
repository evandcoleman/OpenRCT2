/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M31 (D-3803): a layout can hand the player a rundown zoo: ill animals, low needs and dung, all optional.

#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/world/map_generator/HeightMap.hpp>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/care/Care.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <openrct2/zoo/welfare/Welfare.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kPenMinX = 8, kPenMinY = 10, kPenMaxX = 11, kPenMaxY = 15;

    // One capybara pen north of the spine; `penExtra` adds keys to the pen and `animalExtra` keys to its animal entry.
    json_t PenPark(const std::string& animalExtra = "", const std::string& penExtra = "", int count = 3)
    {
        return json_t::parse(R"({
          "schemaVersion": 1, "map": { "width": 32, "height": 32 },
          "ownership": { "ownAll": true, "unown": [[1, 16, 2, 16]] },
          "entrance": { "tile": [3, 16], "facing": "east" },
          "paths": [ { "from": [1, 16], "to": [2, 16] }, { "from": [4, 16], "to": [25, 16] } ],
          "peepSpawns": [ { "tile": [1, 16], "facing": "west" } ],
          "scenario": { "name": "Prebuilt Test", "details": "d", "category": "beginner",
                        "objective": { "kind": "animalsBy", "year": 2, "target": 4 } },
          "pens": [ { "rects": [[8, 10, 11, 15]], "barrier": "zoo.wall.fence_wood",
                      "gate": { "tile": [8, 15], "edge": "south" },
                      "habitat": { "troughs": 1, "enrichment": 1, "foliage": 3 })" + penExtra + R"(,
                      "animals": [ { "species": "zoo.animal.capybara", "count": )" + std::to_string(count) + animalExtra + R"( } ] } ],
          "staff": { "zookeepers": 1 },
          "finances": { "cash": 5000.00, "loan": 0.00, "maxLoan": 5000.00 }, "entranceFee": 3.00 })");
    }

    std::string State(const std::string& body)
    {
        return R"(, "state": {)" + body + "}";
    }

    std::vector<Animal*> Animals()
    {
        std::vector<Animal*> animals;
        for (auto* animal : EntityList<Animal>())
            animals.push_back(animal);
        return animals;
    }

    std::vector<Dung*> DungPiles()
    {
        std::vector<Dung*> piles;
        for (auto* dung : EntityList<Dung>())
            piles.push_back(dung);
        return piles;
    }

    std::string Describe(const std::vector<LayoutError>& errors)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + error.path + ": " + error.message;
        return text;
    }
} // namespace

class ZooLayoutPrebuilt : public ZooTestFixture
{
protected:
    ParsedLayout parseOnly(const json_t& document)
    {
        return ParseLayout(document, "/layouts", [](const std::string&) -> World::MapGenerator::HeightMap {
            throw std::runtime_error("no PNG");
        });
    }

    LayoutBuildResult build(const json_t& document)
    {
        auto parsed = parseOnly(document);
        EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed.errors);
        const auto objectErrors = CheckLayoutObjects(parsed.layout, context->GetObjectRepository());
        EXPECT_TRUE(objectErrors.empty()) << Describe(objectErrors);
        return BuildLayoutPark(gameState(), *context, std::move(parsed.layout));
    }
};

TEST_F(ZooLayoutPrebuilt, IllAnimalsLoadIll)
{
    const auto result = build(PenPark(State(R"("ill": 2, "health": 90)")));
    ASSERT_TRUE(result.success()) << result.errorPath << ": " << result.park.error;

    const auto animals = Animals();
    ASSERT_EQ(animals.size(), 3u);
    EXPECT_EQ(std::count_if(animals.begin(), animals.end(), [](const Animal* a) { return a->condition == AnimalCondition::ill; }), 2);
    for (const auto* animal : animals)
        EXPECT_EQ(animal->health, 90);
}

TEST_F(ZooLayoutPrebuilt, NeedsApplyAfterSpawn)
{
    const auto result = build(PenPark(State(R"("needs": { "food": 40, "water": 30, "space": 200 })")));
    ASSERT_TRUE(result.success()) << result.errorPath << ": " << result.park.error;

    const auto animals = Animals();
    ASSERT_EQ(animals.size(), 3u);
    for (const auto* animal : animals)
    {
        EXPECT_EQ(animal->fullness, 40);
        EXPECT_EQ(animal->thirst, 30);
        EXPECT_EQ(animal->space, 200);
        EXPECT_EQ(animal->welfare, ComputeWelfare(animal->needs()).welfare);
    }
}

TEST_F(ZooLayoutPrebuilt, DungPilesPlaced)
{
    const auto result = build(PenPark("", R"(, "dung": 5)"));
    ASSERT_TRUE(result.success()) << result.errorPath << ": " << result.park.error;

    const auto piles = DungPiles();
    ASSERT_EQ(piles.size(), 5u);
    const auto species = context->GetObjectManager().GetLoadedObjectEntryIndex("zoo.animal.capybara");
    for (const auto* dung : piles)
    {
        const auto tile = TileCoordsXY(CoordsXY{ dung->x, dung->y });
        EXPECT_GE(tile.x, kPenMinX);
        EXPECT_LE(tile.x, kPenMaxX);
        EXPECT_GE(tile.y, kPenMinY);
        EXPECT_LE(tile.y, kPenMaxY);
        EXPECT_EQ(dung->speciesIndex, species);
    }
}

TEST_F(ZooLayoutPrebuilt, IllAboveCountIsRejected)
{
    const auto parsed = parseOnly(PenPark(State(R"("ill": 4)"), "", 3));
    ASSERT_FALSE(parsed.errors.empty());
    EXPECT_NE(parsed.errors.front().path.find("state.ill"), std::string::npos) << Describe(parsed.errors);
}

TEST_F(ZooLayoutPrebuilt, OutOfRangeStateIsRejected)
{
    EXPECT_FALSE(parseOnly(PenPark(State(R"("health": 0)"))).errors.empty());
    EXPECT_FALSE(parseOnly(PenPark(State(R"("needs": { "food": 256 })"))).errors.empty());
    EXPECT_FALSE(parseOnly(PenPark(State(R"("needs": { "mood": 10 })"))).errors.empty());
    EXPECT_FALSE(parseOnly(PenPark("", R"(, "dung": 65)")).errors.empty());
}

TEST_F(ZooLayoutPrebuilt, AbsentKeysBuildUnchanged)
{
    const auto parsed = parseOnly(PenPark());
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed.errors);
    EXPECT_FALSE(parsed.layout.pens[0].animals[0].state.has_value());
    EXPECT_EQ(parsed.layout.pens[0].dung, 0u);

    const auto result = build(PenPark());
    ASSERT_TRUE(result.success()) << result.errorPath << ": " << result.park.error;
    EXPECT_TRUE(DungPiles().empty());
    for (const auto* animal : Animals())
        EXPECT_EQ(animal->condition, AnimalCondition::none);
}

namespace
{
    // Two pens off the spine, each mixing herbivores behind steel: north, two capybaras and a zebra; south, three meerkats
    // and a zebra. Each animal entry takes its `state` from the given strings (empty: no state key).
    json_t TwoPenPark(const std::array<std::string, 4>& states)
    {
        const auto entry = [&states](size_t i, const char* species, int count) {
            return std::string(R"({ "species": ")") + species + R"(", "count": )" + std::to_string(count)
                + (states[i].empty() ? "" : State(states[i])) + " }";
        };
        return json_t::parse(R"({
          "schemaVersion": 1, "map": { "width": 32, "height": 32 },
          "ownership": { "ownAll": true, "unown": [[1, 16, 2, 16]] },
          "entrance": { "tile": [3, 16], "facing": "east" },
          "paths": [ { "from": [1, 16], "to": [2, 16] }, { "from": [4, 16], "to": [25, 16] } ],
          "peepSpawns": [ { "tile": [1, 16], "facing": "west" } ],
          "scenario": { "name": "Prebuilt Test", "details": "d", "category": "beginner",
                        "objective": { "kind": "animalsBy", "year": 2, "target": 4 } },
          "pens": [ { "rects": [[8, 10, 11, 15]], "barrier": "zoo.wall.fence_steel",
                      "gate": { "tile": [8, 15], "edge": "south" },
                      "habitat": { "troughs": 1, "enrichment": 1, "foliage": 3 },
                      "animals": [ )" + entry(0, "zoo.animal.capybara", 2) + ", " + entry(1, "zoo.animal.zebra", 1) + R"( ] },
                    { "rects": [[8, 17, 11, 22]], "barrier": "zoo.wall.fence_steel",
                      "gate": { "tile": [8, 17], "edge": "north" },
                      "habitat": { "troughs": 1, "enrichment": 1, "foliage": 3 },
                      "animals": [ )" + entry(2, "zoo.animal.meerkat", 3) + ", " + entry(3, "zoo.animal.zebra", 1) + R"( ] } ],
          "staff": { "zookeepers": 1 },
          "finances": { "cash": 5000.00, "loan": 0.00, "maxLoan": 5000.00 }, "entranceFee": 3.00 })");
    }

    // The animals of `species` in the pen that holds `tile`.
    std::vector<Animal*> AnimalsOf(GameState_t& gameState, std::string_view species, const TileCoordsXY& tile)
    {
        const auto index = GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(species);
        const auto pen = GetZooState(gameState).enclosures.findByTile(tile);
        std::vector<Animal*> out;
        for (auto* animal : Animals())
            if (animal->speciesIndex == index && pen && animal->enclosure == *pen)
                out.push_back(animal);
        return out;
    }
} // namespace

// Each entry's state lands on that entry's animals only: two entries with different states in one pen, a third in another
// pen, and an entry with no state beside it keeps what a park without any state gives it.
TEST_F(ZooLayoutPrebuilt, StateLandsOnlyOnItsOwnEntry)
{
    constexpr TileCoordsXY kNorth{ 8, 10 };
    constexpr TileCoordsXY kSouth{ 8, 17 };
    const auto plain = build(TwoPenPark({}));
    ASSERT_TRUE(plain.success()) << plain.errorPath << ": " << plain.park.error;
    const auto plainZebras = AnimalsOf(gameState(), "zoo.animal.zebra", kSouth);
    ASSERT_EQ(plainZebras.size(), 1u);
    const auto plainHealth = plainZebras[0]->health;
    const auto plainFullness = plainZebras[0]->fullness;

    const auto result = build(TwoPenPark({ R"("ill": 1, "health": 90)", R"("health": 200, "needs": { "food": 40 })",
                                           R"("health": 120)", "" }));
    ASSERT_TRUE(result.success()) << result.errorPath << ": " << result.park.error;

    const auto capybaras = AnimalsOf(gameState(), "zoo.animal.capybara", kNorth);
    ASSERT_EQ(capybaras.size(), 2u);
    EXPECT_EQ(std::count_if(capybaras.begin(), capybaras.end(), [](const Animal* a) { return a->condition == AnimalCondition::ill; }), 1);
    for (const auto* animal : capybaras)
    {
        EXPECT_EQ(animal->health, 90);
        EXPECT_NE(animal->fullness, 40);
    }

    const auto northZebras = AnimalsOf(gameState(), "zoo.animal.zebra", kNorth);
    ASSERT_EQ(northZebras.size(), 1u);
    EXPECT_EQ(northZebras[0]->health, 200);
    EXPECT_EQ(northZebras[0]->fullness, 40);
    EXPECT_EQ(northZebras[0]->condition, AnimalCondition::none);

    const auto meerkats = AnimalsOf(gameState(), "zoo.animal.meerkat", kSouth);
    ASSERT_EQ(meerkats.size(), 3u);
    for (const auto* animal : meerkats)
    {
        EXPECT_EQ(animal->health, 120);
        EXPECT_EQ(animal->condition, AnimalCondition::none);
        EXPECT_NE(animal->fullness, 40);
    }

    const auto southZebras = AnimalsOf(gameState(), "zoo.animal.zebra", kSouth);
    ASSERT_EQ(southZebras.size(), 1u);
    EXPECT_EQ(southZebras[0]->health, plainHealth);
    EXPECT_EQ(southZebras[0]->fullness, plainFullness);
    EXPECT_EQ(southZebras[0]->condition, AnimalCondition::none);
}
