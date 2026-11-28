/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M26 (D-3731..D-3735): the aquarium's species block generalises into a `display` block. An entity species (one that
// walks, flies or swims in a pen) may carry it to be shown in a house; the legacy `aquarium` block still makes a
// tank-only species; the two never mix.

#include "ZooExhibitFixture.h"
#include "ZooTestData.h"

#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/object/ObjectFactory.h>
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

    std::unique_ptr<Object> LoadCommitted(std::string_view id)
    {
        return ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), false);
    }

    template<typename Mutate>
    std::unique_ptr<Object> LoadMutated(std::string_view id, const std::string& name, Mutate mutate)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(id));
        mutate(root);
        const auto dir = std::filesystem::temp_directory_path() / ("zoo-display-species-" + name);
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        return object;
    }

    constexpr std::string_view kLand = "zoo.animal.capybara";
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";

    json_t DisplayBlock()
    {
        return json_t{ { "kinds", json_t::array({ "habitat_case", "terrarium" }) },
                       { "size", 3 },
                       { "temperature", json_t::array({ "temperate", "tropical" }) },
                       { "groupMin", 2 },
                       { "maxPerDisplay", 4 },
                       { "escapeArtist", true },
                       { "icon", 0 } };
    }

    // D-3735: the six entity species shown indoors, and the kind each lives in.
    struct Shown
    {
        std::string_view id;
        DisplayKind kind;
    };
    constexpr Shown kShown[] = {
        { "zoo.animal.ring_tailed_lemur", DisplayKind::habitatCase },
        { "zoo.animal.nile_crocodile", DisplayKind::terrarium },
        { "zoo.animal.humboldt_penguin", DisplayKind::habitatCase },
        { "zoo.animal.scarlet_macaw", DisplayKind::aviaryRoom },
        { "zoo.animal.gorilla", DisplayKind::habitatCase },
        { "zoo.animal.giant_tortoise", DisplayKind::terrarium },
    };
} // namespace

class ZooDisplaySpecies : public ZooExhibitFixture
{
};

TEST_F(ZooDisplaySpecies, ADisplayBlockReads)
{
    auto object = LoadMutated(kLand, "reads", [](json_t& root) { root["properties"]["display"] = DisplayBlock(); });

    ASSERT_NE(object, nullptr);
    const auto& species = SpeciesOf(object);
    ASSERT_TRUE(species.display.has_value());
    EXPECT_EQ(species.display->kinds, DisplayKindBit(DisplayKind::habitatCase) | DisplayKindBit(DisplayKind::terrarium));
    EXPECT_EQ(species.display->size, 3);
    EXPECT_EQ(species.display->temperature, TemperatureBit(WaterTemperature::temperate) | TemperatureBit(WaterTemperature::tropical));
    EXPECT_EQ(species.display->groupMin, 2);
    EXPECT_EQ(species.display->maxPerDisplay, 4);
    EXPECT_TRUE(species.display->escapeArtist);
    EXPECT_EQ(species.display->icon, 0u);
    EXPECT_FALSE(species.isTankSpecies()) << "a display block does not make the species tank-only";
}

TEST_F(ZooDisplaySpecies, TheAquariumKeyStillReads)
{
    auto object = LoadCommitted(kClownfish);

    ASSERT_NE(object, nullptr);
    const auto& species = SpeciesOf(object);
    ASSERT_TRUE(species.display.has_value());
    EXPECT_EQ(species.display->kinds, DisplayKindBit(DisplayKind::reef));
    EXPECT_TRUE(species.isTankSpecies()) << "the legacy key still means a tank-only species";
}

TEST_F(ZooDisplaySpecies, TheAquariumKeyIsRestrictedToTankKinds)
{
    auto object = LoadMutated(kClownfish, "legacy-kind", [](json_t& root) {
        root["properties"]["aquarium"]["tankKinds"] = json_t::array({ "terrarium" });
    });

    EXPECT_EQ(object, nullptr) << "a legacy block with no tank kind leaves a fish with nowhere to live";
}

TEST_F(ZooDisplaySpecies, BothKeysAreRefused)
{
    auto object = LoadMutated(kLand, "both", [](json_t& root) {
        root["properties"]["display"] = DisplayBlock();
        root["properties"]["aquarium"] = json_t{ { "tankKinds", json_t::array({ "reef" }) },
                                                  { "temperature", json_t::array({ "tropical" }) } };
    });

    EXPECT_EQ(object, nullptr);
}

TEST_F(ZooDisplaySpecies, AnUnknownKindIsRefused)
{
    auto object = LoadMutated(kLand, "unknown-kind", [](json_t& root) {
        auto block = DisplayBlock();
        block["kinds"] = json_t::array({ "aquatic_zoo_case" });
        root["properties"]["display"] = block;
    });

    EXPECT_EQ(object, nullptr);
}

TEST_F(ZooDisplaySpecies, AnEntitySpeciesKeepsItsExhibitKinds)
{
    ASSERT_FALSE(HasFatalFailure());
    for (const auto& shown : kShown)
    {
        SCOPED_TRACE(std::string(shown.id));
        auto object = LoadCommitted(shown.id);
        ASSERT_NE(object, nullptr);
        const auto& species = SpeciesOf(object);
        ASSERT_TRUE(species.display.has_value());
        EXPECT_EQ(species.display->kinds, DisplayKindBit(shown.kind));
        EXPECT_FALSE(species.isTankSpecies());
        EXPECT_FALSE(species.habitat.acceptsKind(ExhibitKind::tank)) << "it is still a pen, water or aviary species";
        // It stays an entity: it has animations, a footprint and a gait.
        EXPECT_GE(species.footprintX, 1);
        EXPECT_GT(species.gaits.walk, 0u);
        // Its display temperature suits the one its kind fixes, so it can be stocked.
        EXPECT_NE(species.display->temperature & TemperatureBit(GetTankSpec(shown.kind).temperature), 0);
    }
}

TEST_F(ZooDisplaySpecies, TheFlamingoIsShownOutdoorsOnly)
{
    auto object = LoadCommitted("zoo.animal.flamingo");

    ASSERT_NE(object, nullptr);
    EXPECT_FALSE(SpeciesOf(object).display.has_value());
}
