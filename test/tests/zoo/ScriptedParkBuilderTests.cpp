/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTestFixture.h"

#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;
using OpenRCT2::Zoo::ScriptedParkBuilder;

using ZooScriptedPark = ZooTestFixture;

TEST_F(ZooScriptedPark, BuildsOpenParkWithPathLoop)
{
    // Spawn path (1..2,16) -> entrance (3,16, facing +x into the park) -> stub (4..7,16) -> 9x9 loop (8..16, 12..20).
    auto result = ScriptedParkBuilder(gameState(), *context)
                      .map(32, 32)
                      .flatLand(14)
                      .ownAll()
                      .unown({ 1, 16 }, { 2, 16 })
                      .parkEntrance({ 3, 16 }, 2)
                      .pathLine({ 1, 16 }, { 2, 16 })
                      .peepSpawn({ 1, 16 }, 0)
                      .pathLine({ 4, 16 }, { 8, 16 })
                      .pathLine({ 8, 12 }, { 16, 12 })
                      .pathLine({ 16, 12 }, { 16, 20 })
                      .pathLine({ 16, 20 }, { 8, 20 })
                      .pathLine({ 8, 20 }, { 8, 12 })
                      .entranceFee(0)
                      .openPark()
                      .finish();
    ASSERT_TRUE(result.success) << result.error;

    constexpr size_t kOutsidePath = 2;
    constexpr size_t kStub = 4;
    constexpr size_t kLoopPerimeter = 4 * 8;
    EXPECT_EQ(gameState().mapSize, TileCoordsXY(32, 32));
    EXPECT_EQ(countPathTiles(), kOutsidePath + kStub + kLoopPerimeter);
    EXPECT_TRUE(Park::IsOpen(gameState().park));
    EXPECT_EQ(gLegacyScene, LegacyScene::playing);

    seed();
    tickDays(2);
    EXPECT_GT(gameState().park.numGuestsInPark, 0u);
}

TEST_F(ZooScriptedPark, ReportsFirstFailingAction)
{
    // A path off the map edge must fail the build with a message, not crash.
    auto result = ScriptedParkBuilder(gameState(), *context).map(16, 16).pathLine({ 0, 4 }, { 3, 4 }).finish();
    EXPECT_FALSE(result.success);
    EXPECT_FALSE(result.error.empty());
    EXPECT_EQ(gLegacyScene, LegacyScene::playing);
}
