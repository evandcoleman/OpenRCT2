/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3650, D-3653: which species swim, and what water role each walker plays, is a fact of the committed objects. The
// hand-kept lists in ZooTestData.h are checked against it, so a species that gains a swim gait cannot slip past the
// swim checks, or swim on its walk frames, while CI stays green.

#include "ZooSpeciesRoster.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <openrct2/core/Json.hpp>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <set>
#include <string>
#include <string_view>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    std::unique_ptr<Object> LoadCommitted(const std::string& id)
    {
        return ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), false);
    }

    const AnimalObject& AsAnimal(const std::unique_ptr<Object>& object)
    {
        return static_cast<const AnimalObject&>(*object);
    }

    // The committed capybara, edited by `mutate`, parsed without images.
    template<typename Mutate>
    std::unique_ptr<Object> LoadMutatedCapybara(const std::string& name, Mutate mutate)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(kCapybaraObjectId));
        mutate(root);
        const auto dir = std::filesystem::temp_directory_path() / ("zoo-swim-roster-" + name);
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        return object;
    }

    std::set<std::string> AsSet(const std::vector<std::string>& ids)
    {
        return { ids.begin(), ids.end() };
    }

    template<typename Ids>
    std::set<std::string> AsSetOf(const Ids& ids)
    {
        std::set<std::string> set;
        for (const auto id : ids)
            set.emplace(id);
        return set;
    }

    // Every committed species, parsed by the game's own loader: the ids that satisfy `pick`.
    template<typename Pick>
    std::set<std::string> PickedFromObjects(Pick pick)
    {
        std::set<std::string> picked;
        for (const auto& entry : CommittedAnimalRoster())
        {
            const auto object = LoadCommitted(entry.id);
            if (object != nullptr && pick(AsAnimal(object).getSpecies()))
                picked.insert(entry.id);
        }
        return picked;
    }
} // namespace

class ZooSwimRoster : public ZooTestFixture
{
};

// The detector, red first: a species with a swim gait and no swim block of its own gets the walk frames in its swim slot
// (D-3104), and the detector must report it; the committed capybara, with its own swim art, passes.
TEST_F(ZooSwimRoster, FallbackDetectorFlagsASwimmerWithoutSwimFrames)
{
    const auto synthetic = LoadMutatedCapybara("no-swim-block", [](auto& root) {
        root["properties"]["animations"].erase("swim");
        root["properties"]["juvenileAnimations"].erase("swim");
    });
    ASSERT_NE(synthetic, nullptr);
    ASSERT_TRUE(AsAnimal(synthetic).getSpecies().canSwim()) << "the synthetic species still has a swim gait";
    const auto problems = SwimFallbackProblems(AsAnimal(synthetic));
    EXPECT_EQ(problems.size(), 2u * kSwimFrames * AnimalObject::kNumViews) << "every adult and juvenile image";
    ASSERT_FALSE(problems.empty());
    EXPECT_NE(problems.front().find("the swim image is the walk image"), std::string::npos) << problems.front();

    const auto committed = LoadCommitted(std::string(kCapybaraObjectId));
    ASSERT_NE(committed, nullptr);
    EXPECT_TRUE(SwimFallbackProblems(AsAnimal(committed)).empty());
}

TEST_F(ZooSwimRoster, SwimmerListMatchesObjectData)
{
    const auto fromObjects = PickedFromObjects([](const AnimalSpecies& s) { return s.canSwim(); });
    EXPECT_EQ(AsSetOf(kSwimmerObjectIds), fromObjects) << "kSwimmerObjectIds in ZooTestData.h against every committed swimmer";
    EXPECT_EQ(AsSet(SwimmerIdsFromData()), fromObjects) << "the JSON shortcut the parameter lists use drifted from the loader";
}

TEST_F(ZooSwimRoster, WaderListMatchesObjectData)
{
    const auto fromObjects = PickedFromObjects([](const AnimalSpecies& s) { return s.waterAccess() == WaterAccess::wade; });
    EXPECT_FALSE(fromObjects.empty()) << "the flamingo wades";
    EXPECT_EQ(AsSetOf(kWaderObjectIds), fromObjects) << "kWaderObjectIds in ZooTestData.h against every committed wader";
    EXPECT_EQ(AsSet(WaderIdsFromData()), fromObjects) << "the JSON shortcut the parameter lists use drifted from the loader";
}

TEST_F(ZooSwimRoster, WalkerListMatchesObjectData)
{
    const auto fromObjects = PickedFromObjects([](const AnimalSpecies& s) { return !s.isDisplayOnly() && !s.canFly(); });
    EXPECT_EQ(AsSetOf(kWalkerObjectIds), fromObjects) << "kWalkerObjectIds in ZooTestData.h against every committed walker";
    EXPECT_EQ(AsSet(WalkerIdsFromData()), fromObjects) << "the JSON shortcut the parameter lists use drifted from the loader";
}

TEST_F(ZooSwimRoster, EverySpeciesHasAPinnedWaterRole)
{
    std::set<std::string> pinned;
    for (const auto& role : kSpeciesWaterRole)
    {
        EXPECT_TRUE(pinned.emplace(role.objectId).second) << role.objectId << " is pinned twice";
        const auto object = LoadCommitted(std::string(role.objectId));
        ASSERT_NE(object, nullptr) << role.objectId;
        EXPECT_EQ(AsAnimal(object).getSpecies().waterAccess(), role.access)
            << role.objectId << ": the object data declares a different water role than the one pinned";
    }
    const auto walkers = PickedFromObjects([](const AnimalSpecies& s) { return !s.isDisplayOnly() && !s.canFly(); });
    EXPECT_EQ(pinned, walkers) << "every walker, and only walkers, carries a pinned water role";
}
