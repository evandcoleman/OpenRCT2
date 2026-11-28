/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 (D-3405): the aquarium's four tank-only species load, a bad `aquarium` block is sanitised, and none of them can be
// put in a pen, water exhibit or aviary on the map.

#include "ZooExhibitFixture.h"
#include "ZooTestData.h"

#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/enclosure/PlacementCheck.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    const AnimalSpecies& SpeciesOf(const std::unique_ptr<Object>& object)
    {
        return static_cast<const AnimalObject*>(object.get())->getSpecies();
    }

    std::unique_ptr<Object> LoadCommitted(std::string_view id, bool images)
    {
        return ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), images);
    }

    template<typename Mutate>
    std::unique_ptr<Object> LoadMutatedClownfish(const std::string& name, Mutate mutate)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath("zoo.animal.clownfish"));
        mutate(root);
        const auto dir = std::filesystem::temp_directory_path() / ("zoo-aquarium-species-" + name);
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        return object;
    }

    struct ExpectedTraits
    {
        std::string_view id;
        DisplayKind tank;
        uint8_t size;
        TemperatureBands temperature;
        uint8_t groupMin;
        uint8_t maxPerTank;
        bool escapeArtist;
        money64 price;
        std::string_view plural;
    };

    constexpr TemperatureBands kTropical = TemperatureBit(WaterTemperature::tropical);
    constexpr TemperatureBands kTemperate = TemperatureBit(WaterTemperature::temperate);
    constexpr TemperatureBands kCold = TemperatureBit(WaterTemperature::cold);

    // D-3405; money in tenths of a pound.
    constexpr ExpectedTraits kExpected[] = {
        { "zoo.animal.clownfish", DisplayKind::reef, 2, kTropical, 2, 0, false, 400, "clownfish" },
        { "zoo.animal.moon_jelly", DisplayKind::jellyfish, 2, kTemperate | kCold, 4, 0, false, 300, "jellyfish" },
        { "zoo.animal.blacktip_reef_shark", DisplayKind::sharkTunnel, 10, kTropical, 1, 0, false, 30000, "reef sharks" },
        { "zoo.animal.giant_pacific_octopus", DisplayKind::octopusDen, 4, kCold, 1, 1, true, 15000, "octopus" },
    };
} // namespace

class ZooAquariumSpecies : public ZooExhibitFixture
{
};

TEST_F(ZooAquariumSpecies, AllFourLoadAsTankSpecies)
{
    ASSERT_EQ(std::size(kExpected), kTankSpeciesObjectIds.size());
    for (const auto& expected : kExpected)
    {
        SCOPED_TRACE(std::string(expected.id));
        auto object = LoadCommitted(expected.id, true);
        ASSERT_NE(object, nullptr);
        ASSERT_EQ(object->GetObjectType(), ObjectType::animal);
        const auto& species = SpeciesOf(object);
        ASSERT_TRUE(species.display.has_value());
        const auto& traits = *species.display;
        EXPECT_EQ(traits.kinds, DisplayKindBit(expected.tank));
        EXPECT_EQ(traits.size, expected.size);
        EXPECT_EQ(traits.temperature, expected.temperature);
        EXPECT_EQ(traits.groupMin, expected.groupMin);
        EXPECT_EQ(traits.maxPerDisplay, expected.maxPerTank);
        EXPECT_EQ(traits.escapeArtist, expected.escapeArtist);
        EXPECT_EQ(species.price, expected.price);
        EXPECT_GT(species.appeal, 0);
        EXPECT_EQ(species.habitat.exhibitKinds, std::vector<ExhibitKind>{ ExhibitKind::tank });
        EXPECT_EQ(static_cast<const AnimalObject*>(object.get())->getPlural(), expected.plural);
        // Image 0 is the icon the Tanks page draws (D-3419).
        EXPECT_GE(object->GetImageTable().GetCount(), 1u);
    }
}

TEST_F(ZooAquariumSpecies, AppealOrdersSharkOctopusJellyClownfish)
{
    const auto appeal = [](std::string_view id) { return SpeciesOf(LoadCommitted(id, false)).appeal; };
    EXPECT_GT(appeal("zoo.animal.blacktip_reef_shark"), appeal("zoo.animal.giant_pacific_octopus"));
    EXPECT_GT(appeal("zoo.animal.giant_pacific_octopus"), appeal("zoo.animal.moon_jelly"));
    EXPECT_GT(appeal("zoo.animal.moon_jelly"), appeal("zoo.animal.clownfish"));
}

TEST_F(ZooAquariumSpecies, BadBlockIsSanitised)
{
    auto object = LoadMutatedClownfish("bad", [](json_t& root) {
        auto& block = root["properties"]["aquarium"];
        block["tankKinds"] = json_t::array({ "pond", "reef" });
        block["size"] = 99;
        block["groupMin"] = 0;
        block["maxPerTank"] = -3;
        block["temperature"] = json_t::array({ "tropical", "boiling" });
        block["escapeArtist"] = "yes";
        root["properties"]["habitat"]["exhibitKinds"] = json_t::array({ "pen" });
    });
    ASSERT_NE(object, nullptr);
    const auto& species = SpeciesOf(object);
    ASSERT_TRUE(species.display.has_value());
    EXPECT_EQ(species.display->kinds, DisplayKindBit(DisplayKind::reef)) << "the unknown kind is dropped";
    EXPECT_EQ(species.display->size, kMaxTankSpeciesSize) << "clamped";
    EXPECT_EQ(species.display->groupMin, 1);
    EXPECT_EQ(species.display->maxPerDisplay, 0);
    EXPECT_EQ(species.display->temperature, kTropical);
    EXPECT_FALSE(species.display->escapeArtist);
    // A tank species lives in a tank, whatever its habitat says.
    EXPECT_EQ(species.habitat.exhibitKinds, std::vector<ExhibitKind>{ ExhibitKind::tank });
}

TEST_F(ZooAquariumSpecies, BlockWithNoUsableTankKindIsDropped)
{
    auto object = LoadMutatedClownfish("no-kind", [](json_t& root) {
        root["properties"]["aquarium"]["tankKinds"] = json_t::array({ "pond" });
    });
    // A tank species with no tank it can live in is a content bug worth stopping on, as a bad `exhibitKinds` is: the
    // load fails rather than leave a fish on land.
    EXPECT_EQ(object, nullptr);
}

TEST_F(ZooAquariumSpecies, LandSpeciesHaveNoAquariumBlock)
{
    for (const auto id : kSpeciesObjectIds)
    {
        SCOPED_TRACE(std::string(id));
        auto object = LoadCommitted(id, false);
        ASSERT_NE(object, nullptr);
        EXPECT_FALSE(SpeciesOf(object).isDisplayOnly());
        EXPECT_FALSE(SpeciesOf(object).habitat.acceptsKind(ExhibitKind::tank));
    }
}

TEST_F(ZooAquariumSpecies, ClownfishIsRefusedOnTheMapWithTheAquariumMessage)
{
    // Each build makes a fresh park (and object list), so the species is loaded after it.
    const auto query = [&](const TileCoordsXY& tile) {
        const auto clownfish = loadSpeciesObject("zoo.animal.clownfish");
        EXPECT_NE(clownfish, kObjectEntryIndexNull);
        const AnimalPlaceAction action(tile.toCoordsXY(), clownfish);
        return GameActions::Query(&action, gameState());
    };
    buildPen();
    auto result = query({ 5, 5 });
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(std::get<StringId>(result.errorMessage), STR_ZOO_LIVES_IN_AQUARIUM);
    buildWaterExhibit();
    result = query({ 5, 4 });
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(std::get<StringId>(result.errorMessage), STR_ZOO_LIVES_IN_AQUARIUM);
}

TEST_F(ZooAquariumSpecies, TheMapPlacementListLeavesOutTankSpecies)
{
    // M24a's open risk: the animal placement window listed the four tank species, which the map then refused.
    const auto capybara = LoadCommitted("zoo.animal.capybara", false);
    const auto clownfish = LoadCommitted("zoo.animal.clownfish", false);
    const auto meerkat = LoadCommitted("zoo.animal.meerkat", false);
    ASSERT_NE(capybara, nullptr);
    ASSERT_NE(clownfish, nullptr);
    ASSERT_NE(meerkat, nullptr);
    const SpeciesLookup lookup = [&](ObjectEntryIndex index) -> const AnimalObject* {
        switch (index)
        {
            case 0:
                return static_cast<const AnimalObject*>(capybara.get());
            case 1:
                return static_cast<const AnimalObject*>(clownfish.get());
            case 3:
                return static_cast<const AnimalObject*>(meerkat.get());
            default:
                return nullptr; // 2: an empty slot
        }
    };
    const auto everythingResearched = [](ObjectEntryIndex) { return true; };
    const auto meerkatInResearch = [](ObjectEntryIndex index) { return index != 3; };

    EXPECT_EQ(MapPlacementSpecies(4, lookup, everythingResearched), (std::vector<ObjectEntryIndex>{ 0, 3 }));
    EXPECT_EQ(MapPlacementSpecies(4, lookup, meerkatInResearch), (std::vector<ObjectEntryIndex>{ 0 }));
}
