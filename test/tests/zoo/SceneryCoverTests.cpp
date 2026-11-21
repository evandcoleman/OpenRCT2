/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// RCT2's own trees, shrubs and flowers count as habitat cover (habitat info item 3, D-3491).

#include "ZooAnimalFixture.h"

#include <gtest/gtest.h>
#include <openrct2/interface/Cursors.h>
#include <openrct2/object/SmallSceneryEntry.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/welfare/Habitat.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

TEST(ZooSceneryCover, ATreeGivesFoliageAndShade)
{
    SmallSceneryEntry entry{};
    entry.tool_id = CursorID::treeDown;
    entry.flags.set(SmallSceneryFlag::isTree);
    EXPECT_EQ(ClassifyLegacyCover(entry), (SceneryCover{ true, true }));
}

TEST(ZooSceneryCover, AShrubGivesFoliageButNoShade)
{
    SmallSceneryEntry entry{};
    entry.tool_id = CursorID::treeDown;
    EXPECT_EQ(ClassifyLegacyCover(entry), (SceneryCover{ true, false }));
}

TEST(ZooSceneryCover, AFlowerGivesFoliageButNoShade)
{
    SmallSceneryEntry entry{};
    entry.tool_id = CursorID::flowerDown;
    EXPECT_EQ(ClassifyLegacyCover(entry), (SceneryCover{ true, false }));
}

TEST(ZooSceneryCover, TallScenerySuchAsATowerIsNotVegetation)
{
    SmallSceneryEntry entry{};
    entry.tool_id = CursorID::houseDown;
    entry.flags.set(SmallSceneryFlag::isTree); // a DAT's height above 64 sets this flag
    EXPECT_EQ(ClassifyLegacyCover(entry), (SceneryCover{}));
}

TEST(ZooSceneryCover, ZooTagsAreTheOnlyRuleForTaggedObjects)
{
    EXPECT_EQ(CoverFromTags(true, false), (SceneryCover{ true, true }));
    EXPECT_EQ(CoverFromTags(false, true), (SceneryCover{ false, true }));
    EXPECT_EQ(CoverFromTags(false, false), (SceneryCover{}));
}

class ZooRct2Cover : public ZooAnimalFixture
{
protected:
    EnclosureId home = EnclosureId::GetNull();

    void buildPen()
    {
        buildPark();
        home = encloseAround({ 5, 5 });
        ASSERT_FALSE(home.IsNull());
    }

    void place(const TileCoordsXY& tile, std::string_view object)
    {
        auto result = ScriptedParkBuilder(gameState(), *context).scenery(tile, object).finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    const EnclosureHabitat* habitat()
    {
        return GetZooState(gameState()).findHabitat(home);
    }
};

TEST_F(ZooRct2Cover, AnRct2TreeRaisesFoliageAndShadeInThePenScan)
{
    buildPen();
    spawnAnimal({ 4, 4 }, home); // a pen with no animal is not kept, so it is not scanned
    place({ 5, 5 }, "rct2.scenery_small.tcf"); // Caucasian Fir
    tick(1);
    ASSERT_NE(habitat(), nullptr);
    EXPECT_EQ(habitat()->foliageTiles, 1);
    EXPECT_EQ(habitat()->shadeTiles, 1);
}

TEST_F(ZooRct2Cover, AnRct2ShrubAndFlowerRaiseFoliageOnly)
{
    buildPen();
    spawnAnimal({ 4, 4 }, home); // a pen with no animal is not kept, so it is not scanned
    place({ 5, 5 }, "rct2.scenery_small.tsh0"); // Bush
    place({ 6, 6 }, "rct2.scenery_small.tg1");  // Gardens
    tick(1);
    ASSERT_NE(habitat(), nullptr);
    EXPECT_EQ(habitat()->foliageTiles, 2);
    EXPECT_EQ(habitat()->shadeTiles, 0);
}

TEST_F(ZooRct2Cover, ZooTaggedScenerySpeaksForItself)
{
    buildPen();
    spawnAnimal({ 4, 4 }, home); // a pen with no animal is not kept, so it is not scanned
    place({ 5, 5 }, "zoo.scenery_small.enrichment_log"); // tree cursor, but tagged: no cover
    place({ 6, 6 }, "zoo.scenery_small.shade_rock");
    tick(1);
    ASSERT_NE(habitat(), nullptr);
    EXPECT_EQ(habitat()->foliageTiles, 0);
    EXPECT_EQ(habitat()->shadeTiles, 1);
}
