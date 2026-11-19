/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M17 (part E, D-2713): the scenery window shows zoo scenery under three tabs of its own, not all of it under
// "Miscellaneous". Every committed zoo scenery and wall object sits in exactly one zoo scenery group, and a zoo park
// loads the groups with them invented.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/G1Element.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectEntryManager.h>
#include <openrct2/object/Object.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/SceneryGroupEntry.h>
#include <openrct2/object/SmallSceneryEntry.h>
#include <openrct2/world/Scenery.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <set>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::array<std::string_view, 5> kZooGroups = {
        "zoo.scenery_group.plants",
        "zoo.scenery_group.fences",
        "zoo.scenery_group.care",
        "zoo.scenery_group.exhibits",
        "zoo.scenery_group.encounters",
    };

    // The scenery window's preview cell inside its border (Scenery.cpp: kSceneryButtonWidth/Height less 2).
    constexpr int32_t kPreviewCellWidth = 64;
    constexpr int32_t kPreviewCellHeight = 78;
    // A preview smaller than this reads as a speck in the cell (the M17 playtest report).
    constexpr int32_t kMinPreviewExtent = 20;

    // Committed zoo objects the scenery window lists: small scenery and walls.
    std::vector<std::string> CommittedSceneryIds()
    {
        std::vector<std::string> ids;
        const auto root = std::filesystem::path(ZOO_SOURCE_DATA_DIR) / "objects";
        for (const auto& dir : std::filesystem::directory_iterator(root))
        {
            const auto id = dir.path().filename().string();
            if (id.starts_with("zoo.scenery_small.") || id.starts_with("zoo.wall."))
                ids.push_back(id);
        }
        std::sort(ids.begin(), ids.end());
        return ids;
    }
} // namespace

class ZooSceneryGroups : public ZooTestFixture
{
};

TEST_F(ZooSceneryGroups, EveryZooSceneryObjectIsInExactlyOneGroup)
{
    std::map<std::string, std::vector<std::string>> groupsOf;
    for (const auto group : kZooGroups)
    {
        const auto path = CommittedObjectJsonPath(group);
        ASSERT_TRUE(std::filesystem::exists(path)) << group;
        const auto root = Json::ReadFromFile(path);
        EXPECT_EQ(root.at("objectType").get<std::string>(), "scenery_group") << group;
        for (const auto& entry : root.at("properties").at("entries"))
            groupsOf[entry.get<std::string>()].push_back(std::string(group));
    }
    const auto ids = CommittedSceneryIds();
    ASSERT_FALSE(ids.empty());
    for (const auto& id : ids)
        EXPECT_EQ(groupsOf[id].size(), 1u) << id;
}

TEST_F(ZooSceneryGroups, ZooParksLoadTheGroupsInvented)
{
    auto result = Zoo::ScriptedParkBuilder(gameState(), *context).map(16, 16).flatLand(14).ownAll().finish();
    ASSERT_TRUE(result.success) << result.error;
    auto& objects = context->GetObjectManager();
    // A park loads the scenery it uses; the groups pick their members up as they load.
    for (const auto& id : CommittedSceneryIds())
        ASSERT_NE(objects.LoadObject(id), nullptr) << id;
    for (const auto group : kZooGroups)
    {
        const auto index = objects.GetLoadedObjectEntryIndex(group);
        ASSERT_NE(index, kObjectEntryIndexNull) << group << " is loaded";
        const auto* entry = ObjectEntryManager::GetObjectEntry<SceneryGroupEntry>(index);
        ASSERT_NE(entry, nullptr);
        EXPECT_FALSE(entry->SceneryEntries.empty()) << group << " resolves its members";
        for (const auto& member : entry->SceneryEntries)
            EXPECT_TRUE(SceneryIsInvented(member)) << group;
        EXPECT_TRUE(SceneryGroupIsInvented(index)) << group;
    }
}

// M17 (part E3, D-2713): zoo sprites are drawn at the map's scale, a fraction of the 64x78 preview cell. Each small
// scenery object names the scale the window draws its preview at, so every preview fills a readable share of the cell
// and none overflows it.
TEST_F(ZooSceneryGroups, SmallSceneryPreviewsFillTheirCell)
{
    for (const auto& id : CommittedSceneryIds())
    {
        if (!id.starts_with("zoo.scenery_small."))
            continue;
        auto object = ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), true);
        ASSERT_NE(object, nullptr) << id;
        const auto* entry = static_cast<const SmallSceneryEntry*>(object->GetLegacyData());
        const int32_t scale = entry->previewScale;
        const auto& table = object->GetImageTable();
        ASSERT_GE(table.GetCount(), 4u) << id;
        // The window draws the first four images, one per rotation.
        for (uint32_t rotation = 0; rotation < 4; rotation++)
        {
            const auto& image = table.GetImages()[rotation];
            EXPECT_GE(std::max<int32_t>(image.width, image.height) * scale, kMinPreviewExtent) << id << " is a speck";
            EXPECT_LE(image.width * scale, kPreviewCellWidth) << id << " overflows the cell";
            EXPECT_LE(image.height * scale, kPreviewCellHeight) << id << " overflows the cell";
        }
    }
}
