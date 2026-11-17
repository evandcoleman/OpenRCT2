/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FakeEnclosureMapView.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/WallObject.h>
#include <openrct2/object/WallSceneryEntry.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/BarrierSecurity.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <openrct2/zoo/enclosure/PlacementCheck.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/EscapeTerrain.h>
#include <openrct2/zoo/harness/Scenarios.h>

#include <filesystem>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// M5 barrier strength (D-1406): a wall keeps in only species whose requirement it meets.
namespace
{
    constexpr uint8_t kWood = 1;
    constexpr uint8_t kSteel = 3;
    constexpr uint8_t kZebra = 2;

    DetectorOptions AtStrength(uint8_t strength)
    {
        DetectorOptions options;
        options.minBarrierStrength = strength;
        return options;
    }

    HabitatPreferences NeedingStrength(uint8_t strength)
    {
        HabitatPreferences prefs;
        prefs.barrierStrength = strength;
        return prefs;
    }
} // namespace

TEST(ZooBarrierStrength, AWeakPanelOpensThePenOnlyForStrongerSpecies)
{
    FakeEnclosureMapView map(16, 16);
    map.fenceRect({ 4, 4 }, { 6, 6 }, kSteel);
    EXPECT_TRUE(DetectRegion(map, { 5, 5 }, AtStrength(kZebra)).enclosed);

    map.clearWalls({ 4, 5 }).wall({ 4, 5 }, kWest, 0, kWood);
    EXPECT_TRUE(DetectRegion(map, { 5, 5 }).enclosed);
    const auto zebra = DetectRegion(map, { 5, 5 }, AtStrength(kZebra));
    EXPECT_FALSE(zebra.enclosed);
    EXPECT_EQ(zebra.reason, RegionReason::leak);
}

TEST(ZooBarrierStrength, ZeroStrengthWallsAreNotBarriers)
{
    FakeEnclosureMapView map(16, 16);
    map.fenceRect({ 4, 4 }, { 6, 6 });
    map.clearWalls({ 4, 5 }).wall({ 4, 5 }, kWest, 0, 0);
    EXPECT_FALSE(DetectRegion(map, { 5, 5 }).enclosed);
    EXPECT_FALSE(IsEdgeBlocked(map, { 4, 5 }, kWest));
}

TEST(ZooBarrierStrength, EscapeesStepThroughWallsWeakerThanTheirSpecies)
{
    FakeEnclosureMapView map(10, 10);
    map.wall({ 4, 4 }, kEast, 0, kWood);
    EXPECT_FALSE(CanEscapeeStep(map, { 4, 4 }, { 5, 4 }, kEast));
    EXPECT_TRUE(CanEscapeeStep(map, { 4, 4 }, { 5, 4 }, kEast, kZebra));

    map.wall({ 5, 4 }, kWest, 0, kSteel);
    EXPECT_FALSE(CanEscapeeStep(map, { 4, 4 }, { 5, 4 }, kEast, kZebra));
}

TEST(ZooBarrierStrength, PlacementIsRefusedBehindAFenceTooWeakForTheSpecies)
{
    FakeEnclosureMapView map(16, 16);
    map.fenceRect({ 4, 4 }, { 6, 6 }, kWood);
    const auto zebra = NeedingStrength(kZebra);
    const auto capybara = NeedingStrength(kWood);

    const auto weak = CheckAnimalPlacement(map, { 5, 5 }, {}, PlacementSpecies{ &zebra, {} });
    EXPECT_FALSE(weak.enclosed);
    EXPECT_EQ(weak.error, STR_ZOO_FENCE_TOO_WEAK);
    EXPECT_TRUE(CheckAnimalPlacement(map, { 5, 5 }, {}, PlacementSpecies{ &capybara, {} }).enclosed);

    FakeEnclosureMapView steel(16, 16);
    steel.fenceRect({ 4, 4 }, { 6, 6 }, kSteel);
    EXPECT_TRUE(CheckAnimalPlacement(steel, { 5, 5 }, {}, PlacementSpecies{ &zebra, {} }).enclosed);
}

class ZooWallBarrierStrength : public ZooTestFixture
{
protected:
    static uint8_t StrengthOf(const std::unique_ptr<Object>& object)
    {
        return static_cast<const WallSceneryEntry*>(object->GetLegacyData())->barrierStrength;
    }

    // Loads a copy of the committed wall JSON after `mutate` edits its properties.
    template<typename Mutate>
    static std::unique_ptr<Object> LoadMutated(std::string_view id, const std::string& name, Mutate mutate)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(id));
        mutate(root["properties"]);
        const auto dir = std::filesystem::temp_directory_path() / ("zoo-wall-object-" + name);
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        return object;
    }
};

TEST_F(ZooWallBarrierStrength, ZooFencesDeclareTheirStrength)
{
    for (const auto& [id, strength] :
         { std::pair{ "zoo.wall.fence_wood", 1 }, std::pair{ "zoo.wall.fence_steel", 3 }, std::pair{ "zoo.wall.fence_gate", 3 },
           // M10 fences copy the wooden fence's properties (D-2009)
           std::pair{ "zoo.wall.fence_rope", 1 }, std::pair{ "zoo.wall.fence_stone", 1 }, std::pair{ "zoo.wall.fence_bamboo", 1 } })
    {
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), false);
        ASSERT_NE(object, nullptr) << id;
        EXPECT_EQ(StrengthOf(object), strength) << id;
    }
}

// Zoo fork (M10, D-2009): properties.colourSettings.defaultPrimary is the colour the park builder places a wall with.
TEST_F(ZooWallBarrierStrength, DefaultPrimaryColourComesFromColourSettings)
{
    const auto colourOf = [](const std::unique_ptr<Object>& object) {
        return static_cast<const WallSceneryEntry*>(object->GetLegacyData())->defaultPrimaryColour;
    };
    const auto wood = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath("zoo.wall.fence_wood"), false);
    ASSERT_NE(wood, nullptr);
    EXPECT_EQ(colourOf(wood), Drawing::Colour::saturatedBrown);
    const auto absent = LoadMutated("zoo.wall.fence_wood", "no-colour", [](json_t& p) { p.erase("colourSettings"); });
    ASSERT_NE(absent, nullptr);
    EXPECT_EQ(colourOf(absent), Drawing::Colour::black) << "absent keeps what the builder always placed";
    const auto unknown = LoadMutated(
        "zoo.wall.fence_wood", "bad-colour", [](json_t& p) { p["colourSettings"]["defaultPrimary"] = "not_a_colour"; });
    ASSERT_NE(unknown, nullptr);
    EXPECT_EQ(colourOf(unknown), Drawing::Colour::black);
}

TEST_F(ZooWallBarrierStrength, WallsWithoutAStrengthKeepTheM1Rule)
{
    const auto wall = LoadMutated("zoo.wall.fence_wood", "plain", [](json_t& p) { p.erase("barrierStrength"); });
    ASSERT_NE(wall, nullptr);
    EXPECT_EQ(StrengthOf(wall), 1);
    const auto door = LoadMutated("zoo.wall.fence_gate", "door", [](json_t& p) { p.erase("barrierStrength"); });
    ASSERT_NE(door, nullptr);
    EXPECT_EQ(StrengthOf(door), 0);
    const auto junk = LoadMutated("zoo.wall.fence_wood", "junk", [](json_t& p) { p["barrierStrength"] = "strong"; });
    ASSERT_NE(junk, nullptr);
    EXPECT_EQ(StrengthOf(junk), 1);
    const auto huge = LoadMutated("zoo.wall.fence_wood", "huge", [](json_t& p) { p["barrierStrength"] = 1000; });
    ASSERT_NE(huge, nullptr);
    EXPECT_EQ(StrengthOf(huge), 255);
}

class ZooWeakFence : public ZooTestFixture
{
protected:
    void build(std::string_view name)
    {
        const auto* scenario = FindScriptedScenario(name);
        ASSERT_NE(scenario, nullptr);
        seed();
        const auto built = scenario->build(gameState(), *context, scenario->defaults);
        ASSERT_TRUE(built.success) << built.error;
        tick(1);
    }

    static Animal* OnlyAnimal()
    {
        Animal* found = nullptr;
        for (auto* animal : EntityList<Animal>())
            found = animal;
        return found;
    }
};

TEST_F(ZooWeakFence, SteelPenHoldsAZebra)
{
    build("m5-zebra");
    auto* zebra = OnlyAnimal();
    ASSERT_NE(zebra, nullptr);
    EXPECT_TRUE(zebra->isHoused());
}

TEST_F(ZooWeakFence, AWoodPanelLetsAZebraOutWithoutChurningThePen)
{
    build("m5-weak-fence");
    auto* zebra = OnlyAnimal();
    ASSERT_NE(zebra, nullptr);
    EXPECT_FALSE(zebra->isHoused());

    // The pen keeps one id while the zebra stands in it unhoused, recompute after recompute.
    auto& zoo = GetZooState(gameState());
    ASSERT_EQ(zoo.enclosures.all().size(), 1u);
    const auto id = zoo.enclosures.all().front().id;
    for (int i = 0; i < 3; i++)
    {
        zoo.enclosuresDirty = true;
        tick(1);
        if (zebra->isHoused() || zoo.enclosures.all().empty())
            break;
        EXPECT_EQ(zoo.enclosures.all().front().id, id);
    }
    EXPECT_FALSE(zebra->isHoused());
}

TEST(ZooBarrierStrength, OnlyAnimalsNeedingMoreThanThePenOffersAreUnhoused)
{
    FakeEnclosureMapView map(16, 16);
    map.fenceRect({ 2, 2 }, { 4, 4 }, kWood).fenceRect({ 8, 8 }, { 10, 10 }, kSteel);
    EnclosureRegistry registry;
    const std::vector<Occupant> occupants{
        { EnclosureId::GetNull(), { 3, 3 } }, // capybara in wood
        { EnclosureId::GetNull(), { 3, 3 } }, // zebra in wood
        { EnclosureId::GetNull(), { 9, 9 } }, // zebra in steel
    };
    const auto assignment = registry.recompute(map, occupants);
    const std::vector<uint8_t> strengths{ kWood, kZebra, kZebra };

    const auto housed = UnhouseWhereBarriersAreTooWeak(map, registry, assignment, strengths);
    EXPECT_EQ(housed[0], assignment[0]);
    EXPECT_TRUE(housed[1].IsNull());
    EXPECT_EQ(housed[2], assignment[2]);
    EXPECT_FALSE(assignment[1].IsNull());
}
