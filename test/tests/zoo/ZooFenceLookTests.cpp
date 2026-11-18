/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Recolourable fences (M10, D-2009): once a zoo fence takes the primary colour, the colour each wall element stores
// is what it draws in. The shipped parks are built by the scripted park builder, so every recolourable zoo wall in
// them must store its object's default colour, the one that matches the fence's look before it was recolourable.

#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/WallObject.h>
#include <openrct2/object/WallSceneryEntry.h>
#include <openrct2/scenes/title/TitleSequence.h>
#include <openrct2/world/Scenery.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/WallElement.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>

#include <optional>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kZooWallPrefix = "zoo.wall.";

    struct FenceLook
    {
        int32_t recolourable = 0;
        std::vector<std::string> mismatches;
    };

    std::string CommittedScenarioPath(const StarterScenario& scenario)
    {
        return std::string(ZOO_SOURCE_DATA_DIR) + "/scenarios/" + std::string(scenario.id) + ".park";
    }

    std::string CommittedTitleSequencePath()
    {
        return std::string(ZOO_SOURCE_DATA_DIR) + "/sequence/zoo.parkseq";
    }
} // namespace

class ZooFence : public ZooTestFixture
{
protected:
    // Every recolourable zoo wall in the loaded park, and those not storing their object's default colour.
    FenceLook fenceLook()
    {
        FenceLook look;
        auto& objectManager = context->GetObjectManager();
        const auto size = gameState().mapSize;
        for (int32_t y = 0; y < size.y; y++)
        {
            for (int32_t x = 0; x < size.x; x++)
            {
                for (const auto* wall : TileElementsView<WallElement>(TileCoordsXY{ x, y }))
                {
                    const auto* object = objectManager.GetLoadedObject<WallObject>(wall->getEntryIndex());
                    const auto* entry = wall->getEntry();
                    if (object == nullptr || entry == nullptr || !object->GetIdentifier().starts_with(kZooWallPrefix)
                        || !entry->flags.has(WallSceneryFlag::hasPrimaryColour))
                        continue;
                    look.recolourable++;
                    if (std::optional(wall->getPrimaryColour()) != entry->defaultPrimaryColour)
                        look.mismatches.push_back(
                            std::string(object->GetIdentifier()) + " at (" + std::to_string(x) + ", " + std::to_string(y)
                            + ") stores colour " + std::to_string(EnumValue(wall->getPrimaryColour())));
                }
            }
        }
        return look;
    }

    void expectDefaultLook(const std::string& park)
    {
        const auto look = fenceLook();
        EXPECT_GT(look.recolourable, 0) << park << " has no recolourable zoo fence";
        for (const auto& mismatch : look.mismatches)
            ADD_FAILURE() << park << ": " << mismatch;
    }
};

TEST_F(ZooFence, ShippedParksKeepFenceLook)
{
    for (const auto& scenario : StarterScenarios())
    {
        ASSERT_TRUE(context->LoadParkFromFile(CommittedScenarioPath(scenario), false, true)) << scenario.id;
        expectDefaultLook(std::string(scenario.id));
    }
    auto sequence = Title::LoadTitleSequence(CommittedTitleSequencePath());
    ASSERT_NE(sequence, nullptr);
    ASSERT_FALSE(sequence->Saves.empty());
    for (size_t i = 0; i < sequence->Saves.size(); i++)
    {
        auto handle = Title::TitleSequenceGetParkHandle(*sequence, i);
        ASSERT_NE(handle, nullptr);
        ASSERT_TRUE(context->LoadParkFromStream(handle->Stream.get(), handle->HintPath));
        expectDefaultLook("title park " + std::to_string(i));
    }
}

// Review fix (D-2015): selecting a zoo fence in the scenery window presets its default colour; an upstream wall, a
// fence without a mask, other scenery and no selection leave the tool's colour alone.
TEST_F(ZooFence, SceneryToolStartsAZooFenceInItsDefaultColour)
{
    auto& objectManager = context->GetObjectManager();
    const auto select = [&](uint8_t type, std::string_view id) {
        EXPECT_NE(objectManager.LoadObject(id), nullptr) << id;
        return ScenerySelection{ type, objectManager.GetLoadedObjectEntryIndex(id) };
    };
    EXPECT_EQ(SceneryDefaultPrimaryColour(select(SCENERY_TYPE_WALL, "zoo.wall.fence_wood")), Drawing::Colour::saturatedBrown);
    EXPECT_EQ(SceneryDefaultPrimaryColour(select(SCENERY_TYPE_WALL, "zoo.wall.fence_steel")), Drawing::Colour::grey);
    EXPECT_EQ(SceneryDefaultPrimaryColour(select(SCENERY_TYPE_WALL, "zoo.wall.fence_stone")), std::nullopt);
    EXPECT_EQ(SceneryDefaultPrimaryColour(select(SCENERY_TYPE_WALL, "rct2.scenery_wall.wfw1")), std::nullopt);
    EXPECT_EQ(SceneryDefaultPrimaryColour(select(SCENERY_TYPE_SMALL, "zoo.scenery_small.bush")), std::nullopt);
    EXPECT_EQ(SceneryDefaultPrimaryColour(ScenerySelection{}), std::nullopt);
}

// M17 (part E, D-2713): the scenery window draws each zoo fence in its own default colour, not the tool's colour
// (which is bordeaux red until something is picked); the selected item shows the tool's colour, which the player
// may have changed, and upstream walls keep upstream's behaviour.
TEST_F(ZooFence, SceneryPreviewsDrawZooFencesInTheirDefaultColour)
{
    auto& objectManager = context->GetObjectManager();
    const auto select = [&](uint8_t type, std::string_view id) {
        EXPECT_NE(objectManager.LoadObject(id), nullptr) << id;
        return ScenerySelection{ type, objectManager.GetLoadedObjectEntryIndex(id) };
    };
    const auto wood = select(SCENERY_TYPE_WALL, "zoo.wall.fence_wood");
    const auto steel = select(SCENERY_TYPE_WALL, "zoo.wall.fence_steel");
    const auto upstream = select(SCENERY_TYPE_WALL, "rct2.scenery_wall.wfw1");
    constexpr auto kTool = Drawing::Colour::bordeauxRed;

    EXPECT_EQ(SceneryPreviewPrimaryColour(wood, steel, kTool), Drawing::Colour::saturatedBrown);
    EXPECT_EQ(SceneryPreviewPrimaryColour(steel, wood, kTool), Drawing::Colour::grey);
    EXPECT_EQ(SceneryPreviewPrimaryColour(steel, steel, Drawing::Colour::yellow), Drawing::Colour::yellow);
    EXPECT_EQ(SceneryPreviewPrimaryColour(upstream, steel, kTool), kTool);
}
