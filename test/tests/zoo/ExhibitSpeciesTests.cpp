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
#include <gtest/gtest.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// M21 species data: which exhibit kinds a species accepts, its water and shade needs, its group size, and the swim and
// fly gaits and animations (D-3104).
class ZooExhibitSpecies : public ZooTestFixture
{
protected:
    // Loads a copy of the committed capybara JSON after `mutate` edits its properties; null when it fails to load.
    template<typename Mutate>
    static std::unique_ptr<Object> LoadMutated(const std::string& name, Mutate mutate)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(kCapybaraObjectId));
        mutate(root["properties"]);
        const auto dir = std::filesystem::temp_directory_path() / ("zoo-exhibit-species-" + name);
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        return object;
    }

    static const AnimalSpecies& SpeciesOf(const std::unique_ptr<Object>& object)
    {
        return static_cast<const AnimalObject*>(object.get())->getSpecies();
    }
};

TEST_F(ZooExhibitSpecies, ASpeciesWithoutExhibitFieldsIsAPenAnimalWithNoWaterShadeOrGroupNeeds)
{
    // the capybara with its swim gait taken out (it swims since D-3610): every other field is a plain pen animal's
    const auto object = LoadMutated("plain", [](json_t& p) { p["gaits"].erase("swim"); });
    ASSERT_NE(object, nullptr);
    const auto& habitat = SpeciesOf(object).habitat;
    EXPECT_EQ(habitat.exhibitKinds, std::vector<ExhibitKind>{ ExhibitKind::pen });
    EXPECT_FALSE(habitat.water.has_value());
    EXPECT_EQ(habitat.shadeShare, 0);
    EXPECT_EQ(habitat.groupMin, 0);
    EXPECT_EQ(SpeciesOf(object).gaits.swim, 0u);
    EXPECT_EQ(SpeciesOf(object).gaits.fly, 0u);
}

TEST_F(ZooExhibitSpecies, ExhibitKindsAreReadSortedAndUnique)
{
    const auto object = LoadMutated("kinds", [](json_t& p) {
        p["habitat"]["exhibitKinds"] = json_t::array({ "water", "pen", "water" });
    });
    ASSERT_NE(object, nullptr);
    EXPECT_EQ(SpeciesOf(object).habitat.exhibitKinds, (std::vector<ExhibitKind>{ ExhibitKind::pen, ExhibitKind::water }));
}

TEST_F(ZooExhibitSpecies, AnUnknownOrEmptyExhibitKindFailsTheLoad)
{
    EXPECT_EQ(
        LoadMutated("unknown", [](json_t& p) { p["habitat"]["exhibitKinds"] = json_t::array({ "pen", "aquarium" }); }), nullptr);
    EXPECT_EQ(LoadMutated("empty", [](json_t& p) { p["habitat"]["exhibitKinds"] = json_t::array(); }), nullptr);
    EXPECT_EQ(LoadMutated("scalar", [](json_t& p) { p["habitat"]["exhibitKinds"] = "water"; }), nullptr);
}

TEST_F(ZooExhibitSpecies, WaterNeedsShadeAndGroupSizeAreRead)
{
    const auto object = LoadMutated("needs", [](json_t& p) {
        p["habitat"]["water"] = { { "minDeepTiles", 4 }, { "landShare", json_t::array({ 20, 60 }) } };
        p["habitat"]["shadeShare"] = 0.25;
        p["habitat"]["groupSize"] = { { "min", 4 }, { "max", 12 } };
    });
    ASSERT_NE(object, nullptr);
    const auto& habitat = SpeciesOf(object).habitat;
    ASSERT_TRUE(habitat.water.has_value());
    EXPECT_EQ(habitat.water->minDeepTiles, 4);
    EXPECT_EQ(habitat.water->landShareMin, 20);
    EXPECT_EQ(habitat.water->landShareMax, 60);
    EXPECT_EQ(habitat.shadeShare, 25);
    EXPECT_EQ(habitat.groupMin, 4);
    EXPECT_EQ(habitat.groupMax, 12);
}

TEST_F(ZooExhibitSpecies, ABackwardsLandShareOrGroupIsRejected)
{
    EXPECT_EQ(
        LoadMutated(
            "share",
            [](json_t& p) { p["habitat"]["water"] = { { "minDeepTiles", 4 }, { "landShare", json_t::array({ 60, 20 }) } }; }),
        nullptr);
    EXPECT_EQ(
        LoadMutated("group", [](json_t& p) { p["habitat"]["groupSize"] = { { "min", 6 }, { "max", 3 } }; }), nullptr);
}

TEST_F(ZooExhibitSpecies, SwimAndFlyGaitsAreOptionalAndCountTowardTheStepBound)
{
    const auto object = LoadMutated("gaits", [](json_t& p) {
        p["gaits"]["swim"] = 0.9;
        p["gaits"]["fly"] = 2.5;
    });
    ASSERT_NE(object, nullptr);
    const auto& gaits = SpeciesOf(object).gaits;
    EXPECT_GT(gaits.swim, 0u);
    EXPECT_GT(gaits.fly, gaits.swim);
    // 2.5 tiles a second is 2 world units a tick.
    EXPECT_EQ(gaits.maxStepPerTick(), 2);
}

TEST_F(ZooExhibitSpecies, AnInvalidSwimGaitFailsTheLoad)
{
    EXPECT_EQ(LoadMutated("badswim", [](json_t& p) { p["gaits"]["swim"] = 0; }), nullptr);
    EXPECT_EQ(LoadMutated("hugefly", [](json_t& p) { p["gaits"]["fly"] = 9; }), nullptr);
}

TEST_F(ZooExhibitSpecies, SwimAndFlyAnimationsFallBackToTheWalkFrames)
{
    const auto object = LoadMutated("anims", [](json_t&) {});
    ASSERT_NE(object, nullptr);
    const auto& animal = *static_cast<const AnimalObject*>(object.get());
    EXPECT_EQ(animal.getFrameCount(AnimalAnimation::swim), animal.getFrameCount(AnimalAnimation::walk));
    EXPECT_EQ(
        animal.getRelativeImage(AnimalAnimation::fly, 3, 1), animal.getRelativeImage(AnimalAnimation::walk, 3, 1));
}

TEST_F(ZooExhibitSpecies, ADeclaredSwimAnimationHasItsOwnImages)
{
    const auto object = LoadMutated("ownswim", [](json_t& p) {
        p["animations"]["swim"] = { { "offset", 200 }, { "frameOffsets", json_t::array({ 0, 1 }) } };
    });
    ASSERT_NE(object, nullptr);
    const auto& animal = *static_cast<const AnimalObject*>(object.get());
    EXPECT_EQ(animal.getFrameCount(AnimalAnimation::swim), 2);
    EXPECT_EQ(animal.getRelativeImage(AnimalAnimation::swim, 1, 2), 200u + 4 + 2);
    EXPECT_GE(animal.getRequiredImageCount(), 200u + 8);
}
