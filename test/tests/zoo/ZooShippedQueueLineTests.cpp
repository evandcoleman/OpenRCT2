/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3831: a player can lay a queue line in every shipped zoo scenario. D-3530 gave the five starters RCT2's queue
// surfaces, but the generated layouts (M25..M32) loaded none, so the Footpath window's queue button had nothing to offer
// there. The test loads each park in data/zoo/scenarios as shipped and asks what the window would: which queue surfaces
// are offered (QueueSurfaceChoices mirrors the filter in WindowFootpathShowFootpathTypesDialog and
// FootpathGetDefaultSurface in openrct2-ui), then lays one with the same FootpathPlaceAction the window sends.

#include "ZooTestFixture.h"

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/GameActionResult.h>
#include <openrct2/actions/footpath/FootpathPlaceAction.h>
#include <openrct2/object/FootpathEntry.h>
#include <openrct2/object/FootpathSurfaceObject.h>
#include <openrct2/object/ObjectLimits.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/MapOwnership.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace fs = std::filesystem;

namespace
{
    const std::string kSourceData = ZOO_SOURCE_DATA_DIR;

    // Every park the game ships under data/zoo/scenarios, by file stem, sorted.
    std::vector<std::string> ShippedScenarioIds()
    {
        std::vector<std::string> ids;
        for (const auto& entry : fs::directory_iterator(kSourceData + "/scenarios"))
            if (entry.path().extension() == ".park")
                ids.push_back(entry.path().stem().string());
        std::sort(ids.begin(), ids.end());
        return ids;
    }

    // The surfaces the Footpath window's queue button lists in a normal (non-editor, no sandbox) game.
    std::vector<ObjectEntryIndex> QueueSurfaceChoices()
    {
        std::vector<ObjectEntryIndex> choices;
        auto& objects = GetContext()->GetObjectManager();
        for (ObjectEntryIndex i = 0; i < kMaxFootpathSurfaceObjects; i++)
        {
            const auto* surface = objects.GetLoadedObject<FootpathSurfaceObject>(i);
            if (surface == nullptr || (surface->Flags & FOOTPATH_ENTRY_FLAG_SHOW_ONLY_IN_SCENARIO_EDITOR) != 0)
                continue;
            if ((surface->Flags & FOOTPATH_ENTRY_FLAG_IS_QUEUE) != 0)
                choices.push_back(i);
        }
        return choices;
    }

    // An owned, dry, flat tile with nothing on it: where a player would start a queue line on open ground.
    bool FindFreeTile(CoordsXYZ& out)
    {
        const auto size = getGameState().mapSize;
        for (int32_t y = 2; y < size.y - 2; y++)
        {
            for (int32_t x = 2; x < size.x - 2; x++)
            {
                const TileCoordsXY tile{ x, y };
                const auto* surface = MapGetSurfaceElementAt(tile);
                if (surface == nullptr || !surface->getOwnership().has(OwnershipFlag::landOwned) || surface->getSlope() != 0
                    || surface->getWaterHeight() != 0 || !surface->isLastForTile())
                    continue;
                out = { tile.toCoordsXY(), surface->getBaseZ() };
                return true;
            }
        }
        return false;
    }

    bool IsQueuePathAt(const CoordsXYZ& at)
    {
        for (const auto* path : TileElementsView<PathElement>(TileCoordsXY(CoordsXY{ at.x, at.y })))
            if (!path->isGhost())
                return path->isQueue();
        return false;
    }
} // namespace

class ZooShippedQueueLine : public ZooTestFixture, public testing::WithParamInterface<std::string>
{
};

TEST_P(ZooShippedQueueLine, ThePlayerCanOfferAndLayAQueueLine)
{
    seed();
    ASSERT_TRUE(context->LoadParkFromFile(kSourceData + "/scenarios/" + GetParam() + ".park", false, true));

    const auto choices = QueueSurfaceChoices();
    ASSERT_FALSE(choices.empty()) << GetParam() << ": the Footpath window's queue button would list no queue surface";

    CoordsXYZ at;
    ASSERT_TRUE(FindFreeTile(at)) << GetParam() << ": no owned flat dry tile to build on";
    auto place = GameActions::FootpathPlaceAction(
        at, FootpathSlope{ FootpathSlopeType::flat, 0 }, choices.front(), 0, kInvalidDirection, PathConstructFlag::IsQueue);
    // Outside the update loop Execute only enqueues what it assumes came from the UI; the test plays the update loop.
    gInUpdateCode = true;
    const auto result = GameActions::Execute(&place, gameState());
    gInUpdateCode = false;
    ASSERT_EQ(result.error, GameActions::Status::ok) << GetParam() << ": FootpathPlaceAction refused it (status " << static_cast<int>(result.error) << ")";
    EXPECT_TRUE(IsQueuePathAt(at)) << GetParam() << ": the placed path is not a queue";
}

INSTANTIATE_TEST_SUITE_P(
    ShippedScenarios, ZooShippedQueueLine, testing::ValuesIn(ShippedScenarioIds()),
    [](const testing::TestParamInfo<std::string>& info) {
        auto name = info.param;
        std::replace(name.begin(), name.end(), '-', '_');
        return name;
    });
