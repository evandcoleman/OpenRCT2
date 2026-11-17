/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/core/Path.hpp>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/world/Footpath.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/zoo/MinimalPark.h>
#include <openrct2/opendata/OpenDataRuntime.h>

using namespace OpenRCT2;

TEST(ZooRuntime, ParseTruthyAcceptsCommonOnValues)
{
    for (auto v : { "1", "true", "TRUE", "yes", "on" })
        EXPECT_TRUE(OpenData::ParseTruthy(v)) << v;
    for (auto v : { "", "0", "false", "no", "off", "garbage" })
        EXPECT_FALSE(OpenData::ParseTruthy(v)) << v;
}

static size_t CountFootpathTiles(const Zoo::MinimalParkResult& result)
{
    size_t count = 0;
    for (const auto& tile : result.pathTiles)
    {
        for (auto* el : TileElementsView<PathElement>(tile))
        {
            if (el != nullptr)
                count++;
        }
    }
    return count;
}

class ZooHeadlessTests : public testing::Test
{
protected:
    std::unique_ptr<IContext> _context;

    void SetUp() override
    {
        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;
        _context = CreateContext();
        ASSERT_TRUE(_context->Initialise());
    }
};

TEST_F(ZooHeadlessTests, CreatesMinimalParkWithPathsAndTicks)
{
    auto& gameState = getGameState();
    Zoo::MinimalParkOptions options{};
    options.mapSize = { 32, 32 };
    options.pathLength = 5;

    auto result = Zoo::CreateMinimalPark(*_context, gameState, options);

    ASSERT_TRUE(result.success) << result.error;
    EXPECT_EQ(result.pathTiles.size(), 5u);
    EXPECT_EQ(CountFootpathTiles(result), 5u);
    EXPECT_EQ(gameState.mapSize.x, 32);
    EXPECT_EQ(gLegacyScene, LegacyScene::playing);

    const auto ticksBefore = gameState.currentTicks;
    for (int i = 0; i < 100; i++)
        gameStateUpdateLogic();
    EXPECT_EQ(gameState.currentTicks, ticksBefore + 100);
}

TEST_F(ZooHeadlessTests, MinimalParkRoundTripsThroughParkFile)
{
    auto& gameState = getGameState();
    auto result = Zoo::CreateMinimalPark(*_context, gameState, {});
    ASSERT_TRUE(result.success) << result.error;

    auto tmpPath = (std::filesystem::temp_directory_path() / "zoo-minimal-roundtrip.park").string();
    ASSERT_TRUE(ScenarioSave(gameState, tmpPath, {}));

    // Wipe the map so the load must restore it.
    gameStateInitAll(gameState, { 16, 16 });
    ASSERT_TRUE(_context->LoadParkFromFile(tmpPath));
    std::filesystem::remove(tmpPath);

    auto& loaded = getGameState();
    EXPECT_EQ(loaded.mapSize.x, Zoo::MinimalParkOptions{}.mapSize.x);
    EXPECT_EQ(CountFootpathTiles(result), result.pathTiles.size());
}
