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

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <openrct2/core/Json.hpp>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <string>
#include <string_view>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    std::unique_ptr<Object> LoadCapybara(bool loadImages)
    {
        return ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(kCapybaraObjectId), loadImages);
    }

    // Loads a copy of the committed capybara JSON after `mutate` edits it (no images).
    template<typename Mutate>
    std::unique_ptr<Object> LoadMutatedCapybara(const std::string& name, Mutate mutate)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(kCapybaraObjectId));
        mutate(root);
        const auto dir = std::filesystem::temp_directory_path() / ("zoo-animal-object-" + name);
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        return object;
    }
} // namespace

namespace
{
    uint32_t Q16PerTick(double tilesPerSecond)
    {
        return static_cast<uint32_t>(std::lround(tilesPerSecond * 32.0 / 40.0 * 65536.0));
    }
} // namespace

class ZooAnimalObject : public ZooTestFixture
{
};

TEST_F(ZooAnimalObject, ParsesCommittedCapybara)
{
    auto object = LoadCapybara(false);
    ASSERT_NE(object, nullptr);
    ASSERT_EQ(object->GetObjectType(), ObjectType::animal);
    auto* animal = static_cast<AnimalObject*>(object.get());

    EXPECT_EQ(animal->GetIdentifier(), kCapybaraObjectId);
    const auto& species = animal->getSpecies();
    EXPECT_EQ(species.appeal, 40);
    EXPECT_EQ(species.price, 4000);
    // Committed capybara gaits 0.092 / 0.23 / 0.23 tiles a game-second and a 1.47-unit stride (D-2701, D-2702).
    EXPECT_EQ(species.gaits.amble, Q16PerTick(0.092));
    EXPECT_EQ(species.gaits.walk, Q16PerTick(0.23));
    EXPECT_EQ(species.gaits.run, Q16PerTick(0.23));
    EXPECT_EQ(species.walkStride, static_cast<uint32_t>(std::lround(1.47 * 65536)));
    EXPECT_EQ(species.gaits.maxStepPerTick(), 1);
    EXPECT_EQ(species.foodDecayPer128Ticks, 1);
    EXPECT_EQ(species.mealSize, 64);
    EXPECT_EQ(species.hungryThreshold, 96);
    EXPECT_EQ(species.footprintX, 1);
    EXPECT_EQ(species.footprintY, 1);
    // M4 needs (D-1002).
    EXPECT_EQ(species.thirstDecayPer128Ticks, 2);
    EXPECT_EQ(species.drinkSize, 192);
    EXPECT_EQ(species.thirstyThreshold, 128);
    EXPECT_EQ(species.spacePerAnimal, 4);
    EXPECT_EQ(species.enrichmentWanted, 1);
    EXPECT_EQ(species.feedCostPerRation, 20);

    EXPECT_EQ(animal->getFrameCount(AnimalAnimation::walk), 8);
    EXPECT_EQ(animal->getFrameCount(AnimalAnimation::idle), 4);
    EXPECT_EQ(animal->getFrameCount(AnimalAnimation::eat), 6);
    // Frame-major, direction-minor: idle starts after 8 walk frames x 4 views.
    EXPECT_EQ(animal->getRelativeImage(AnimalAnimation::walk, 0, 0), 0u);
    EXPECT_EQ(animal->getRelativeImage(AnimalAnimation::walk, 1, 3), 7u);
    EXPECT_EQ(animal->getRelativeImage(AnimalAnimation::idle, 0, 1), 33u);
    EXPECT_EQ(animal->getRelativeImage(AnimalAnimation::eat, 5, 2), 48u + 5 * 4 + 2);
    // Frames wrap instead of reading past the animation.
    EXPECT_EQ(animal->getRelativeImage(AnimalAnimation::idle, 4, 0), 32u);
}

TEST_F(ZooAnimalObject, RejectsMissingRequiredAnimation)
{
    auto root = Json::ReadFromFile(CommittedObjectJsonPath(kCapybaraObjectId));
    root["properties"]["animations"].erase("eat");
    const auto dir = std::filesystem::temp_directory_path() / "zoo-animal-object-missing-eat";
    std::filesystem::create_directories(dir);
    const auto path = (dir / "object.json").string();
    Json::WriteToFile(path, root);

    auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
    std::filesystem::remove_all(dir);

    EXPECT_EQ(object, nullptr);
}

// Missing keys fail the load cleanly instead of tripping nlohmann's const operator[] assert.
TEST_F(ZooAnimalObject, RejectsMissingFootprint)
{
    EXPECT_EQ(LoadMutatedCapybara("no-footprint", [](json_t& root) { root["properties"].erase("footprint"); }), nullptr);
}

TEST_F(ZooAnimalObject, RejectsMissingAnimations)
{
    EXPECT_EQ(LoadMutatedCapybara("no-animations", [](json_t& root) { root["properties"].erase("animations"); }), nullptr);
}

TEST_F(ZooAnimalObject, RejectsMissingProperties)
{
    EXPECT_EQ(LoadMutatedCapybara("no-properties", [](json_t& root) { root.erase("properties"); }), nullptr);
}

// Animals move at most 2 units per tick (the no-teleport bound); faster species are clamped.
TEST_F(ZooAnimalObject, RejectsMissingNeedProperty)
{
    EXPECT_EQ(LoadMutatedCapybara("no-thirst", [](json_t& root) { root["properties"].erase("thirstyThreshold"); }), nullptr);
}

TEST_F(ZooAnimalObject, ReadsRootTags)
{
    auto object = LoadMutatedCapybara("tags", [](json_t& root) { root["tags"] = json_t::array({ "water", "enrichment" }); });
    ASSERT_NE(object, nullptr);
    EXPECT_TRUE(object->HasTag("water"));
    EXPECT_TRUE(object->HasTag("enrichment"));
    EXPECT_FALSE(object->HasTag("food"));
}

TEST_F(ZooAnimalObject, IgnoresTagsThatAreNotStrings)
{
    auto object = LoadMutatedCapybara("bad-tags", [](json_t& root) { root["tags"] = json_t::array({ 3, "water" }); });
    ASSERT_NE(object, nullptr);
    EXPECT_EQ(object->GetTags(), std::vector<std::string>{ "water" });
}

TEST_F(ZooAnimalObject, RejectsGaitsOutsideTheRange)
{
    // Each gait must be above 0 and at most 3 tiles a game-second (D-2701).
    EXPECT_EQ(LoadMutatedCapybara("gait-zero", [](json_t& root) { root["properties"]["gaits"]["amble"] = 0; }), nullptr);
    EXPECT_EQ(LoadMutatedCapybara("gait-fast", [](json_t& root) { root["properties"]["gaits"]["run"] = 3.5; }), nullptr);
    EXPECT_EQ(LoadMutatedCapybara("gait-text", [](json_t& root) { root["properties"]["gaits"]["walk"] = "slow"; }), nullptr);
    EXPECT_EQ(LoadMutatedCapybara("no-gaits", [](json_t& root) { root["properties"].erase("gaits"); }), nullptr);
}

TEST_F(ZooAnimalObject, FastestGaitBoundsTheStepPerTick)
{
    auto object = LoadMutatedCapybara("gait-max", [](json_t& root) { root["properties"]["gaits"]["run"] = 3; });
    ASSERT_NE(object, nullptr);
    // 3 tiles a second is 2.4 units a tick: an animal may move 3 whole units in one tick.
    EXPECT_EQ(static_cast<AnimalObject*>(object.get())->getSpecies().gaits.maxStepPerTick(), 3);
}

TEST_F(ZooAnimalObject, RejectsAZeroWalkStride)
{
    EXPECT_EQ(LoadMutatedCapybara("stride-zero", [](json_t& root) { root["properties"]["walkStride"] = 0; }), nullptr);
}

TEST_F(ZooAnimalObject, MissingWalkStrideFallsBackToTheDefault)
{
    auto object = LoadMutatedCapybara("no-stride", [](json_t& root) { root["properties"].erase("walkStride"); });
    ASSERT_NE(object, nullptr);
    EXPECT_EQ(static_cast<AnimalObject*>(object.get())->getSpecies().walkStride, kDefaultWalkStride);
}

TEST_F(ZooAnimalObject, ImageCountMatchesFramesTimesFourViews)
{
    auto object = LoadCapybara(true);
    ASSERT_NE(object, nullptr);
    auto* animal = static_cast<AnimalObject*>(object.get());

    // The adult set, then the juvenile set with the same frames (D-1907), the dung pile (D-1408), then the swim frames
    // the capybara gained later, adult and juvenile (D-3610), so the frames reach one past the pile.
    constexpr uint32_t kLand = 2 * (8 + 4 + 6) * AnimalObject::kNumViews;
    constexpr uint32_t kFrames = kLand + 2 * 8 * AnimalObject::kNumViews;
    EXPECT_EQ(animal->getRequiredImageCount(), kFrames + 1);
    // Then the zoom-1 and zoom-2 variants of every frame (D-2004).
    EXPECT_EQ(animal->GetImageTable().GetCount(), kFrames + 1 + 2 * kFrames);
}

TEST_F(ZooAnimalObject, RepositoryFindsInstalledCapybara)
{
    // The game loads species through the object repository (installed data), not the
    // source tree. A stale or missing install fails here first.
    auto& objectManager = context->GetObjectManager();
    auto* object = objectManager.LoadObject(kCapybaraObjectId);
    ASSERT_NE(object, nullptr);
    EXPECT_EQ(object->GetObjectType(), ObjectType::animal);
}

// M5 habitat schema (properties.habitat, tools/zoo-art/README.md).
TEST_F(ZooAnimalObject, ParsesCapybaraHabitat)
{
    auto object = LoadCapybara(false);
    ASSERT_NE(object, nullptr);
    const auto& habitat = static_cast<AnimalObject*>(object.get())->getSpecies().habitat;
    EXPECT_EQ(habitat.preferredSurface, "rct2.terrain_surface.grass");
    EXPECT_EQ(habitat.foliagePercent, 40);
    EXPECT_TRUE(habitat.needsWater);
    EXPECT_TRUE(habitat.needsFloodedWater);
    EXPECT_EQ(habitat.barrierStrength, 1);
    EXPECT_EQ(habitat.compatibilityGroups, (std::vector<std::string>{ "herbivore", "south_america" }));
}

TEST_F(ZooAnimalObject, ObjectWithoutHabitatGetsDefaults)
{
    auto object = LoadMutatedCapybara("no-habitat", [](json_t& root) { root["properties"].erase("habitat"); });
    ASSERT_NE(object, nullptr);
    EXPECT_EQ(static_cast<AnimalObject*>(object.get())->getSpecies().habitat, HabitatPreferences{});
}

TEST_F(ZooAnimalObject, HabitatValuesAreSanitised)
{
    auto object = LoadMutatedCapybara("bad-habitat", [](json_t& root) {
        auto& habitat = root["properties"]["habitat"];
        habitat["preferredSurface"] = 7;
        habitat["foliageDensity"] = 3.5;
        habitat["needsWater"] = "yes";
        habitat["waterDepth"] = 9;
        habitat["barrierStrength"] = 12;
        habitat["compatibilityGroups"] = json_t::array({ "bird", 4, "bird", "", "aardvark" });
    });
    ASSERT_NE(object, nullptr);
    const auto& habitat = static_cast<AnimalObject*>(object.get())->getSpecies().habitat;
    EXPECT_EQ(habitat.preferredSurface, "");
    EXPECT_EQ(habitat.foliagePercent, 100);
    EXPECT_TRUE(habitat.needsWater);
    EXPECT_TRUE(habitat.needsFloodedWater);
    EXPECT_EQ(habitat.barrierStrength, kMaxBarrierStrength);
    EXPECT_EQ(habitat.compatibilityGroups, (std::vector<std::string>{ "aardvark", "bird" }));
}

// D-3622: `exclusive` is off unless the object sets it to a boolean true.
TEST_F(ZooAnimalObject, ExclusiveHabitatFlagIsReadAsABoolean)
{
    const auto exclusiveWith = [&](const char* name, json_t value) {
        auto object = LoadMutatedCapybara(name, [&](json_t& root) { root["properties"]["habitat"]["exclusive"] = value; });
        EXPECT_NE(object, nullptr);
        return object != nullptr && static_cast<AnimalObject*>(object.get())->getSpecies().habitat.exclusive;
    };
    EXPECT_TRUE(exclusiveWith("exclusive-true", true));
    EXPECT_FALSE(exclusiveWith("exclusive-false", false));
    EXPECT_FALSE(exclusiveWith("exclusive-text", "yes"));
    auto plain = LoadCapybara(false);
    ASSERT_NE(plain, nullptr);
    EXPECT_FALSE(static_cast<AnimalObject*>(plain.get())->getSpecies().habitat.exclusive);
}

TEST_F(ZooAnimalObject, NegativeHabitatValuesClampToTheLowestSetting)
{
    auto object = LoadMutatedCapybara("negative-habitat", [](json_t& root) {
        auto& habitat = root["properties"]["habitat"];
        habitat["foliageDensity"] = -1;
        habitat["waterDepth"] = -2;
        habitat["barrierStrength"] = 0;
        habitat["needsWater"] = false;
    });
    ASSERT_NE(object, nullptr);
    const auto& habitat = static_cast<AnimalObject*>(object.get())->getSpecies().habitat;
    EXPECT_EQ(habitat.foliagePercent, 0);
    EXPECT_FALSE(habitat.needsWater);
    EXPECT_FALSE(habitat.needsFloodedWater);
    EXPECT_EQ(habitat.barrierStrength, kMinBarrierStrength);
}

TEST_F(ZooAnimalObject, EveryCommittedSpeciesLoadsWithItsImages)
{
    for (const auto id : kSpeciesObjectIds)
    {
        SCOPED_TRACE(std::string(id));
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), true);
        ASSERT_NE(object, nullptr);
        auto* animal = static_cast<AnimalObject*>(object.get());
        // + dung pile (+ the ground shadow of a flier, M21c), + a zoom-1 and a zoom-2 variant of every frame (D-2004).
        // A species with frames appended after the pile (the capybara's swim, D-3610) counts the pile among them.
        const auto extras = 1u + (animal->getSpecies().shadowImage.has_value() ? 1u : 0u);
        const bool pileInside = animal->getSpecies().dungImage.value_or(UINT32_MAX) < animal->getRequiredImageCount();
        const auto frames = animal->getRequiredImageCount() - (pileInside ? 1u : 0u);
        // + the display icon an exhibit-house species appends after the zoom sets (M26; a tank species' icon is image 0).
        // The expectation comes from the raw object JSON, so a missing icon image fails this check; the icon is the last image.
        const auto declaresIcon = CommittedObjectDeclaresDisplayIcon(id);
        const auto iconImages = declaresIcon ? 1u : 0u;
        const auto imageCount = animal->GetImageTable().GetCount();
        EXPECT_EQ(imageCount, frames + 2 * frames + extras + iconImages);
        if (declaresIcon)
        {
            ASSERT_TRUE(animal->getSpecies().display.has_value());
            EXPECT_EQ(animal->getSpecies().display->icon, imageCount - 1) << "the display icon is the object's last image";
        }
        EXPECT_TRUE(animal->hasJuvenileImages());
        EXPECT_FALSE(animal->getSpecies().habitat.compatibilityGroups.empty());
        EXPECT_FALSE(animal->getSpecies().habitat.preferredSurface.empty());
    }
}

TEST_F(ZooAnimalObject, RepositoryFindsEveryInstalledSpecies)
{
    auto& objectManager = context->GetObjectManager();
    for (const auto id : kSpeciesObjectIds)
    {
        SCOPED_TRACE(std::string(id));
        auto* object = objectManager.LoadObject(id);
        ASSERT_NE(object, nullptr);
        EXPECT_EQ(object->GetObjectType(), ObjectType::animal);
    }
}

TEST_F(ZooAnimalObject, ParsesCapybaraLifecycle)
{
    auto object = LoadCapybara(false);
    ASSERT_NE(object, nullptr);
    const auto& lifecycle = static_cast<AnimalObject*>(object.get())->getSpecies().lifecycle;
    ASSERT_TRUE(lifecycle.has_value());
    EXPECT_EQ(lifecycle->maturityDays, 90);
    EXPECT_EQ(lifecycle->lifespanDays, 700);
    EXPECT_EQ(lifecycle->elderPercent, 20);
    EXPECT_EQ(lifecycle->gestationDays, 30);
    EXPECT_EQ(lifecycle->litterMin, 1);
    EXPECT_EQ(lifecycle->litterMax, 3);
    EXPECT_EQ(lifecycle->breedingIntervalDays, 60);
    EXPECT_EQ(lifecycle->conceptionChance, 32);
    EXPECT_EQ(lifecycle->minBreedingWelfare, 160);
}

TEST_F(ZooAnimalObject, EveryCommittedSpeciesHasALifecycle)
{
    for (const auto id : kSpeciesObjectIds)
    {
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), false);
        ASSERT_NE(object, nullptr) << id;
        const auto& lifecycle = static_cast<AnimalObject*>(object.get())->getSpecies().lifecycle;
        ASSERT_TRUE(lifecycle.has_value()) << id;
        EXPECT_LT(lifecycle->maturityDays, lifecycle->lifespanDays) << id;
        EXPECT_LE(lifecycle->litterMin, lifecycle->litterMax) << id;
    }
}

TEST_F(ZooAnimalObject, ObjectWithoutLifecycleHasNone)
{
    auto object = LoadMutatedCapybara("no-lifecycle", [](json_t& root) { root["properties"].erase("lifecycle"); });
    ASSERT_NE(object, nullptr);
    EXPECT_FALSE(static_cast<AnimalObject*>(object.get())->getSpecies().lifecycle.has_value());
}

TEST_F(ZooAnimalObject, LifecycleBlockSanitised)
{
    auto object = LoadMutatedCapybara("bad-lifecycle", [](json_t& root) {
        auto& lifecycle = root["properties"]["lifecycle"];
        lifecycle["maturityDays"] = "soon";       // wrong type: default
        lifecycle["lifespanDays"] = 40;           // below maturity: raised past it
        lifecycle["elderShare"] = 7.5;            // clamped to 1
        lifecycle["gestationDays"] = 0;           // clamped to 1
        lifecycle["litter"] = json_t::array({ 6, 2 }); // min above max: min lowered
        lifecycle["breedingIntervalDays"] = -4;   // clamped to 0
        lifecycle["conceptionChance"] = 900;      // clamped to 255
        lifecycle["minBreedingWelfare"] = true;   // wrong type: default
    });
    ASSERT_NE(object, nullptr);
    const auto& lifecycle = static_cast<AnimalObject*>(object.get())->getSpecies().lifecycle;
    ASSERT_TRUE(lifecycle.has_value());
    const LifecycleParams defaults;
    EXPECT_EQ(lifecycle->maturityDays, defaults.maturityDays);
    EXPECT_EQ(lifecycle->lifespanDays, defaults.maturityDays + 1);
    EXPECT_EQ(lifecycle->elderPercent, 100);
    EXPECT_EQ(lifecycle->gestationDays, 1);
    EXPECT_EQ(lifecycle->litterMin, 2);
    EXPECT_EQ(lifecycle->litterMax, 2);
    EXPECT_EQ(lifecycle->breedingIntervalDays, 0);
    EXPECT_EQ(lifecycle->conceptionChance, 255);
    EXPECT_EQ(lifecycle->minBreedingWelfare, defaults.minBreedingWelfare);

    auto notObject = LoadMutatedCapybara("lifecycle-not-object", [](json_t& root) { root["properties"]["lifecycle"] = 3; });
    ASSERT_NE(notObject, nullptr);
    EXPECT_FALSE(static_cast<AnimalObject*>(notObject.get())->getSpecies().lifecycle.has_value());

    auto badLitter = LoadMutatedCapybara("bad-litter", [](json_t& root) { root["properties"]["lifecycle"]["litter"] = 4; });
    ASSERT_NE(badLitter, nullptr);
    const auto& litter = static_cast<AnimalObject*>(badLitter.get())->getSpecies().lifecycle;
    ASSERT_TRUE(litter.has_value());
    EXPECT_EQ(litter->litterMin, defaults.litterMin);
    EXPECT_EQ(litter->litterMax, defaults.litterMax);
}

// `properties.care` (M11, D-2103): optional and sanitised like the lifecycle block.
TEST_F(ZooAnimalObject, CareBlockSanitised)
{
    for (const auto id : kSpeciesObjectIds)
    {
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), false);
        ASSERT_NE(object, nullptr) << id;
        EXPECT_TRUE(static_cast<AnimalObject*>(object.get())->getSpecies().care.has_value()) << id;
    }

    auto noCare = LoadMutatedCapybara("no-care", [](json_t& root) { root["properties"].erase("care"); });
    ASSERT_NE(noCare, nullptr);
    EXPECT_FALSE(static_cast<AnimalObject*>(noCare.get())->getSpecies().care.has_value());

    auto notObject = LoadMutatedCapybara("care-not-object", [](json_t& root) { root["properties"]["care"] = "sickly"; });
    ASSERT_NE(notObject, nullptr);
    EXPECT_FALSE(static_cast<AnimalObject*>(notObject.get())->getSpecies().care.has_value());

    auto bad = LoadMutatedCapybara("bad-care", [](json_t& root) {
        auto& care = root["properties"]["care"];
        care["illnessChance"] = 100000;   // clamped to 65535
        care["injuryChance"] = "often";   // wrong type: default
        care["illnessHealthLoss"] = 0;    // clamped to 1: an illness always progresses
        care["injuryHealthCap"] = -20;    // clamped to 1: an injury never kills
    });
    ASSERT_NE(bad, nullptr);
    const auto& care = static_cast<AnimalObject*>(bad.get())->getSpecies().care;
    ASSERT_TRUE(care.has_value());
    const CareParams defaults;
    EXPECT_EQ(care->illnessChance, 65535);
    EXPECT_EQ(care->injuryChance, defaults.injuryChance);
    EXPECT_EQ(care->illnessHealthLoss, 1);
    EXPECT_EQ(care->injuryHealthCap, 1);

    auto empty = LoadMutatedCapybara("empty-care", [](json_t& root) { root["properties"]["care"] = json_t::object(); });
    ASSERT_NE(empty, nullptr);
    const auto& emptyCare = static_cast<AnimalObject*>(empty.get())->getSpecies().care;
    ASSERT_TRUE(emptyCare.has_value());
    EXPECT_EQ(*emptyCare, defaults);
}

namespace
{
    constexpr std::array kAllAnimations = { AnimalAnimation::walk, AnimalAnimation::idle, AnimalAnimation::eat };

    // Every juvenile image lookup equals the adult one: the object has no juvenile set to use.
    void ExpectJuvenileUsesAdultImages(const AnimalObject& animal)
    {
        for (const auto anim : kAllAnimations)
        {
            for (uint8_t frame = 0; frame < animal.getFrameCount(anim); frame++)
            {
                for (uint8_t view = 0; view < AnimalObject::kNumViews; view++)
                {
                    EXPECT_EQ(
                        animal.getRelativeImage(anim, frame, view, LifeStage::juvenile),
                        animal.getRelativeImage(anim, frame, view, LifeStage::adult));
                }
            }
        }
    }
} // namespace

// The committed juvenile set follows the adult one image for image; elders draw as adults (D-1907).
TEST_F(ZooAnimalObject, JuvenileSetFollowsTheAdultSet)
{
    auto object = LoadCapybara(true);
    ASSERT_NE(object, nullptr);
    const auto& animal = *static_cast<AnimalObject*>(object.get());
    ASSERT_TRUE(animal.hasJuvenileImages());
    constexpr uint32_t kAdultImages = (8 + 4 + 6) * AnimalObject::kNumViews;
    for (const auto anim : kAllAnimations)
    {
        for (uint8_t frame = 0; frame < animal.getFrameCount(anim); frame++)
        {
            for (uint8_t view = 0; view < AnimalObject::kNumViews; view++)
            {
                const auto adult = animal.getRelativeImage(anim, frame, view, LifeStage::adult);
                EXPECT_EQ(animal.getRelativeImage(anim, frame, view, LifeStage::juvenile), adult + kAdultImages);
                EXPECT_EQ(animal.getRelativeImage(anim, frame, view, LifeStage::elder), adult);
            }
        }
    }
}

TEST_F(ZooAnimalObject, JuvenileSetMustMatchAdultFrames)
{
    // One frame short of the adult walk: the whole set is dropped with a warning, not just the walk.
    auto shortWalk = LoadMutatedCapybara("juvenile-short-walk", [](json_t& root) {
        root["properties"]["juvenileAnimations"]["walk"]["frameOffsets"].erase(0);
    });
    ASSERT_NE(shortWalk, nullptr);
    const auto& shortAnimal = *static_cast<AnimalObject*>(shortWalk.get());
    EXPECT_FALSE(shortAnimal.hasJuvenileImages());
    ExpectJuvenileUsesAdultImages(shortAnimal);
    // the adult set alone: walk, idle and eat, then its swim frames after the dung pile (D-3610)
    EXPECT_EQ(shortAnimal.getRequiredImageCount(), 145 + 8 * AnimalObject::kNumViews);

    // A missing animation drops it too; a malformed one does not fail the object.
    auto noEat = LoadMutatedCapybara("juvenile-no-eat", [](json_t& root) { root["properties"]["juvenileAnimations"].erase("eat"); });
    ASSERT_NE(noEat, nullptr);
    EXPECT_FALSE(static_cast<AnimalObject*>(noEat.get())->hasJuvenileImages());
    auto badOffset = LoadMutatedCapybara("juvenile-bad-offset", [](json_t& root) {
        root["properties"]["juvenileAnimations"]["idle"]["offset"] = "later";
    });
    ASSERT_NE(badOffset, nullptr);
    EXPECT_FALSE(static_cast<AnimalObject*>(badOffset.get())->hasJuvenileImages());
}

TEST_F(ZooAnimalObject, JuvenileFallsBackToAdult)
{
    auto object = LoadMutatedCapybara("no-juvenile", [](json_t& root) { root["properties"].erase("juvenileAnimations"); });
    ASSERT_NE(object, nullptr);
    const auto& animal = *static_cast<AnimalObject*>(object.get());
    EXPECT_FALSE(animal.hasJuvenileImages());
    ExpectJuvenileUsesAdultImages(animal);
}

namespace
{
    struct PinnedAnimation
    {
        const char* name;
        uint32_t offset;
        size_t frames;
    };

    struct PinnedLayout
    {
        std::vector<PinnedAnimation> adult;
        std::vector<PinnedAnimation> juvenile;
        uint32_t dungImage;
        std::optional<uint32_t> shadowImage; // fliers (M21c): the image straight after the dung pile
    };

    void ExpectPinnedLayout(std::string_view id, const PinnedLayout& layout)
    {
        SCOPED_TRACE(std::string(id));
        const auto root = Json::ReadFromFile(CommittedObjectJsonPath(id));
        const auto& properties = root.at("properties");
        const auto asset = std::string(id.substr(id.rfind('.') + 1));
        const auto checkSet = [&](const json_t& set, const std::vector<PinnedAnimation>& pinned, const std::string& prefix) {
            EXPECT_EQ(set.size(), pinned.size());
            for (const auto& [name, offset, frames] : pinned)
            {
                const auto& animation = set.at(name);
                EXPECT_EQ(animation.at("offset").get<uint32_t>(), offset) << name;
                const auto& frameOffsets = animation.at("frameOffsets");
                ASSERT_EQ(frameOffsets.size(), frames) << name;
                for (size_t frame = 0; frame < frames; frame++)
                {
                    EXPECT_EQ(frameOffsets[frame].get<size_t>(), frame) << name;
                    for (size_t view = 0; view < AnimalObject::kNumViews; view++)
                    {
                        char file[96];
                        std::snprintf(
                            file, sizeof(file), "images/%s_%s%s_f%02zu_d%zu.png", asset.c_str(), prefix.c_str(), name, frame,
                            view);
                        EXPECT_EQ(root.at("images")[offset + frame * AnimalObject::kNumViews + view].at("path"), file);
                    }
                }
            }
        };
        checkSet(properties.at("animations"), layout.adult, "");
        checkSet(properties.at("juvenileAnimations"), layout.juvenile, "juvenile_");
        EXPECT_EQ(properties.at("dungImage").get<uint32_t>(), layout.dungImage);
        EXPECT_EQ(root.at("images")[layout.dungImage].at("path"), "images/" + asset + "_dung.png");
        EXPECT_EQ(properties.contains("shadowImage"), layout.shadowImage.has_value());
        if (layout.shadowImage.has_value())
        {
            EXPECT_EQ(properties.at("shadowImage").get<uint32_t>(), *layout.shadowImage);
            EXPECT_EQ(root.at("images")[*layout.shadowImage].at("path"), "images/" + asset + "_shadow.png");
        }
    }
} // namespace

// An art pass never moves an image the sim or the paint code indexes (D-2010): the adult set, the juvenile set and the
// dung pile keep the indices and frame counts they had before M10, and new images only ever go after them.
TEST_F(ZooAnimalObject, ArtImagesAppendOnly)
{
    const PinnedLayout land{ { { "walk", 0, 8 }, { "idle", 32, 4 }, { "eat", 48, 6 } },
                             { { "walk", 72, 8 }, { "idle", 104, 4 }, { "eat", 120, 6 } },
                             144,
                             std::nullopt };
    // Swimmers (M21b, D-3117) were born with swim frames after eat, adult then juvenile, then the dung pile.
    const PinnedLayout swimmer{ { { "walk", 0, 8 }, { "idle", 32, 4 }, { "eat", 48, 6 }, { "swim", 72, 8 } },
                                { { "walk", 104, 8 }, { "idle", 136, 4 }, { "eat", 152, 6 }, { "swim", 176, 8 } },
                                208,
                                std::nullopt };
    // Fliers (M21c) were born with fly frames after eat, adult then juvenile, the dung pile, then the ground shadow.
    const PinnedLayout flier{ { { "walk", 0, 8 }, { "idle", 32, 4 }, { "eat", 48, 6 }, { "fly", 72, 8 } },
                              { { "walk", 104, 8 }, { "idle", 136, 4 }, { "eat", 152, 6 }, { "fly", 176, 8 } },
                              208,
                              209 };
    // The capybara learned to swim after its land art (D-3610), the elephant (D-3651), the tiger and the polar bear
    // (D-3654) after theirs, and the flamingo to wade (D-3652, its wade pose in the swim slot): their land layout is the M9
    // one, and the swim-slot frames follow the dung pile, adult then juvenile.
    const PinnedLayout lateSwimmer{ { { "walk", 0, 8 }, { "idle", 32, 4 }, { "eat", 48, 6 }, { "swim", 145, 8 } },
                                    { { "walk", 72, 8 }, { "idle", 104, 4 }, { "eat", 120, 6 }, { "swim", 177, 8 } },
                                    144,
                                    std::nullopt };
    for (const auto id : kSpeciesObjectIds)
    {
        const bool swims = std::find(kSwimmerObjectIds.begin(), kSwimmerObjectIds.end(), id) != kSwimmerObjectIds.end();
        const bool flies = std::find(kFlierObjectIds.begin(), kFlierObjectIds.end(), id) != kFlierObjectIds.end();
        ExpectPinnedLayout(id, HasLateSwimSlot(id) ? lateSwimmer : flies ? flier : swims ? swimmer : land);
    }
}
