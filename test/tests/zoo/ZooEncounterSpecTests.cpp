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

#include <filesystem>
#include <openrct2/core/Json.hpp>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/zoo/encounter/EncounterSpec.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <optional>
#include <string>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // Loads a copy of a committed species JSON after `mutate` edits it (no images).
    template<typename Mutate>
    std::unique_ptr<Object> LoadMutated(std::string_view id, const std::string& name, Mutate mutate)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(id));
        mutate(root);
        const auto dir = std::filesystem::temp_directory_path() / ("zoo-encounter-spec-" + name);
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        return object;
    }

    const std::optional<EncounterSpec>& SpecOf(const std::unique_ptr<Object>& object)
    {
        return static_cast<AnimalObject*>(object.get())->getSpecies().encounter;
    }

    std::optional<EncounterSpec> CommittedSpec(std::string_view id)
    {
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), false);
        EXPECT_NE(object, nullptr) << id;
        return object == nullptr ? std::nullopt : SpecOf(object);
    }
} // namespace

class ZooEncounterSpec : public ZooTestFixture
{
};

TEST_F(ZooEncounterSpec, CommittedSpeciesCarryTheD3304Table)
{
    const auto zebra = CommittedSpec("zoo.animal.zebra");
    ASSERT_TRUE(zebra.has_value());
    EXPECT_EQ(zebra->kind, EncounterKind::feed);
    EXPECT_EQ(zebra->price, 30);
    EXPECT_EQ(zebra->dailyPerAnimal, 6);

    const auto flamingo = CommittedSpec("zoo.animal.flamingo");
    ASSERT_TRUE(flamingo.has_value());
    EXPECT_EQ(flamingo->kind, EncounterKind::feed);
    EXPECT_EQ(flamingo->price, 30);
    EXPECT_EQ(flamingo->dailyPerAnimal, 4);

    const auto capybara = CommittedSpec("zoo.animal.capybara");
    ASSERT_TRUE(capybara.has_value());
    EXPECT_EQ(capybara->kind, EncounterKind::meet);
    EXPECT_EQ(capybara->price, 25);
    EXPECT_EQ(capybara->dailyPerAnimal, 6);

    const auto tortoise = CommittedSpec("zoo.animal.giant_tortoise");
    ASSERT_TRUE(tortoise.has_value());
    EXPECT_EQ(tortoise->kind, EncounterKind::meet);
    EXPECT_EQ(tortoise->price, 20);
    EXPECT_EQ(tortoise->dailyPerAnimal, 3);

    // D-3625: the lemur walk is a meet; the red panda is shy and has none (D-3629).
    const auto lemur = CommittedSpec("zoo.animal.ring_tailed_lemur");
    ASSERT_TRUE(lemur.has_value());
    EXPECT_EQ(lemur->kind, EncounterKind::meet);
    EXPECT_EQ(lemur->price, 25);
    EXPECT_EQ(lemur->dailyPerAnimal, 4);

    EXPECT_FALSE(CommittedSpec("zoo.animal.red_panda").has_value());

    // D-3625: the giraffe is fed by hand; the kangaroo gives none.
    const auto giraffe = CommittedSpec("zoo.animal.giraffe");
    ASSERT_TRUE(giraffe.has_value());
    EXPECT_EQ(giraffe->kind, EncounterKind::feed);
    EXPECT_EQ(giraffe->price, 35);
    EXPECT_EQ(giraffe->dailyPerAnimal, 5);
    EXPECT_FALSE(CommittedSpec("zoo.animal.red_kangaroo").has_value());

    // D-3625: the lion (for safety) and the elephant (the spec asks for none) give none; the art started as the zebra's.
    EXPECT_FALSE(CommittedSpec("zoo.animal.lion").has_value());
    EXPECT_FALSE(CommittedSpec("zoo.animal.elephant").has_value());
    EXPECT_FALSE(CommittedSpec("zoo.animal.otter").has_value());

    // D-3657: the white rhino is met at its fence; the gorilla gives none (great-ape welfare).
    const auto rhino = CommittedSpec("zoo.animal.white_rhino");
    ASSERT_TRUE(rhino.has_value());
    EXPECT_EQ(rhino->kind, EncounterKind::meet);
    EXPECT_EQ(rhino->price, 35);
    EXPECT_EQ(rhino->dailyPerAnimal, 3);
    EXPECT_FALSE(CommittedSpec("zoo.animal.gorilla").has_value());

    // D-3657: the hippo is fed by hand ("Hippo breakfast": the object format has no field for a session's title); the
    // crocodile (for safety) gives none, and neither do the tiger and the polar bear.
    const auto hippo = CommittedSpec("zoo.animal.hippo");
    ASSERT_TRUE(hippo.has_value());
    EXPECT_EQ(hippo->kind, EncounterKind::feed);
    EXPECT_EQ(hippo->price, 40);
    EXPECT_EQ(hippo->dailyPerAnimal, 3);
    EXPECT_FALSE(CommittedSpec("zoo.animal.nile_crocodile").has_value());
    EXPECT_FALSE(CommittedSpec("zoo.animal.tiger").has_value());
    EXPECT_FALSE(CommittedSpec("zoo.animal.polar_bear").has_value());
}

TEST_F(ZooEncounterSpec, MissingOrMalformedBlockMeansNoEncounters)
{
    auto none = LoadMutated("zoo.animal.zebra", "none", [](json_t& root) { root["properties"].erase("encounter"); });
    ASSERT_NE(none, nullptr);
    EXPECT_FALSE(SpecOf(none).has_value());

    auto notObject = LoadMutated(
        "zoo.animal.zebra", "not-object", [](json_t& root) { root["properties"]["encounter"] = "yes please"; });
    ASSERT_NE(notObject, nullptr);
    EXPECT_FALSE(SpecOf(notObject).has_value());

    auto badKind = LoadMutated(
        "zoo.animal.zebra", "bad-kind", [](json_t& root) { root["properties"]["encounter"]["kind"] = "ride"; });
    ASSERT_NE(badKind, nullptr);
    EXPECT_FALSE(SpecOf(badKind).has_value());

    auto kindWrongType = LoadMutated(
        "zoo.animal.zebra", "kind-wrong-type", [](json_t& root) { root["properties"]["encounter"]["kind"] = 3; });
    ASSERT_NE(kindWrongType, nullptr);
    EXPECT_FALSE(SpecOf(kindWrongType).has_value());

    auto noKind = LoadMutated(
        "zoo.animal.zebra", "no-kind", [](json_t& root) { root["properties"]["encounter"].erase("kind"); });
    ASSERT_NE(noKind, nullptr);
    EXPECT_FALSE(SpecOf(noKind).has_value());
}

TEST_F(ZooEncounterSpec, ValuesAreClampedAndWrongTypesFallBack)
{
    auto clamped = LoadMutated("zoo.animal.zebra", "clamped", [](json_t& root) {
        auto& encounter = root["properties"]["encounter"];
        encounter["price"] = 99999999;
        encounter["dailyPerAnimal"] = 0;
    });
    ASSERT_NE(clamped, nullptr);
    ASSERT_TRUE(SpecOf(clamped).has_value());
    EXPECT_EQ(SpecOf(clamped)->price, kMaxEncounterPrice);
    EXPECT_EQ(SpecOf(clamped)->dailyPerAnimal, 1); // never 0: an allowance of 0 would stress on the first session

    auto negative = LoadMutated("zoo.animal.zebra", "negative", [](json_t& root) {
        root["properties"]["encounter"]["price"] = -5;
        root["properties"]["encounter"]["dailyPerAnimal"] = 1000;
    });
    ASSERT_NE(negative, nullptr);
    ASSERT_TRUE(SpecOf(negative).has_value());
    EXPECT_EQ(SpecOf(negative)->price, 0);
    EXPECT_EQ(SpecOf(negative)->dailyPerAnimal, kMaxEncounterDailyPerAnimal);

    auto wrongTypes = LoadMutated("zoo.animal.zebra", "wrong-types", [](json_t& root) {
        root["properties"]["encounter"]["price"] = "cheap";
        root["properties"]["encounter"]["dailyPerAnimal"] = true;
    });
    ASSERT_NE(wrongTypes, nullptr);
    ASSERT_TRUE(SpecOf(wrongTypes).has_value());
    const EncounterSpec defaults;
    EXPECT_EQ(SpecOf(wrongTypes)->price, defaults.price);
    EXPECT_EQ(SpecOf(wrongTypes)->dailyPerAnimal, defaults.dailyPerAnimal);
}
