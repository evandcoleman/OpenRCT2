/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <gtest/gtest.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/scenario/ScenarioCategory.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Scenario;

// D-3802: zoo parks under the "real" category are headed "Real Zoos"; RCT real parks and other categories are unchanged.
TEST(ZooScenarioSelect, RealHeadingIsRealZoosOnlyForZooParks)
{
    EXPECT_EQ(ScenarioCategoryHeading(Category::real, true), STR_ZOO_REAL_ZOOS);
    EXPECT_EQ(ScenarioCategoryHeading(Category::real, false), STR_REAL_PARKS);
}

TEST(ZooScenarioSelect, OtherCategoriesKeepTheirHeadingForZooParks)
{
    for (uint8_t i = 0; i < EnumValue(Category::count); i++)
    {
        const auto category = static_cast<Category>(i);
        if (category == Category::real)
            continue;
        EXPECT_EQ(ScenarioCategoryHeading(category, true), kScenarioCategoryStringIds[i]);
        EXPECT_EQ(ScenarioCategoryHeading(category, false), kScenarioCategoryStringIds[i]);
    }
}
