/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M18 review P1-A: the research priority checkboxes are laid out from the priorities group's live top, so the
// title bar's offset (Enlarged UI) moves them with the group, and an upstream park's seven rows give exactly the
// template's group and window (Research.cpp and Finances.cpp: group 96..202, window 207 high).

#include <gtest/gtest.h>
#include <utility>
#include <openrct2-ui/windows/ResearchPriorityLayout.h>
#include <openrct2/interface/Widget.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Ui::Windows;

namespace
{
    constexpr int32_t kTemplateGroupTop = 96;
    constexpr int32_t kTemplateFirstRowTop = 108;
    constexpr int32_t kTemplateGroupBottom = 202; // top 96, 107 tall
    constexpr int32_t kTemplateWindowHeight = 207;
    constexpr size_t kUpstreamRows = 7; // transport .. scenery
    constexpr size_t kZooRowsWithAnimals = 5;
    constexpr int32_t kEnlargedTitleOffset = kTitleHeightLarge - kTitleHeightNormal;
} // namespace

TEST(ZooResearchLayout, UpstreamRowsMatchTheTemplate)
{
    const auto layout = LayoutResearchPriorities(kTemplateGroupTop, kUpstreamRows);
    EXPECT_EQ(layout.rowTop(0), kTemplateFirstRowTop);
    EXPECT_EQ(layout.groupBottom, kTemplateGroupBottom);
    EXPECT_EQ(layout.windowHeight, kTemplateWindowHeight);
}

// Enlarged UI pushes every widget under the title bar down; the rows, the group and the window move with it.
TEST(ZooResearchLayout, EnlargedUiMovesTheRowsWithTheGroup)
{
    const auto layout = LayoutResearchPriorities(kTemplateGroupTop + kEnlargedTitleOffset, kUpstreamRows);
    EXPECT_EQ(layout.rowTop(0), kTemplateFirstRowTop + kEnlargedTitleOffset) << "the first box clears the caption";
    EXPECT_EQ(layout.groupBottom, kTemplateGroupBottom + kEnlargedTitleOffset);
    EXPECT_EQ(layout.windowHeight, kTemplateWindowHeight + kEnlargedTitleOffset) << "the last row is not clipped";
    EXPECT_LE(layout.rowTop(kUpstreamRows - 1) + layout.rowHeight, layout.groupBottom - kResearchPriorityGroupPadding);
}

// A zoo park's rows close up: the group and window shrink by whole rows.
TEST(ZooResearchLayout, FewerRowsShrinkTheGroupAndWindow)
{
    const auto upstream = LayoutResearchPriorities(kTemplateGroupTop, kUpstreamRows);
    const auto zoo = LayoutResearchPriorities(kTemplateGroupTop, kZooRowsWithAnimals);
    const int32_t shrink = static_cast<int32_t>(kUpstreamRows - kZooRowsWithAnimals) * kResearchPriorityRowStep;
    EXPECT_EQ(zoo.groupBottom, upstream.groupBottom - shrink);
    EXPECT_EQ(zoo.windowHeight, upstream.windowHeight - shrink);
}

// M18 review: every priority checkbox's tooltip matches the label it shows, upstream's and the zoo's alike.
TEST(ZooResearchLayout, EveryPriorityLabelHasAMatchingTooltip)
{
    const std::pair<StringId, StringId> expected[] = {
        { STR_RESEARCH_NEW_TRANSPORT_RIDES, STR_RESEARCH_NEW_TRANSPORT_RIDES_TIP },
        { STR_RESEARCH_NEW_GENTLE_RIDES, STR_RESEARCH_NEW_GENTLE_RIDES_TIP },
        { STR_RESEARCH_NEW_ROLLER_COASTERS, STR_RESEARCH_NEW_ROLLER_COASTERS_TIP },
        { STR_RESEARCH_NEW_THRILL_RIDES, STR_RESEARCH_NEW_THRILL_RIDES_TIP },
        { STR_RESEARCH_NEW_WATER_RIDES, STR_RESEARCH_NEW_WATER_RIDES_TIP },
        { STR_RESEARCH_NEW_SHOPS_AND_STALLS, STR_RESEARCH_NEW_SHOPS_AND_STALLS_TIP },
        { STR_RESEARCH_NEW_SCENERY_AND_THEMING, STR_RESEARCH_NEW_SCENERY_AND_THEMING_TIP },
        { STR_ZOO_RESEARCH_TRANSPORT, STR_ZOO_RESEARCH_TRANSPORT_TIP },
        { STR_ZOO_RESEARCH_FAMILY_RIDES, STR_ZOO_RESEARCH_FAMILY_RIDES_TIP },
        { STR_ZOO_RESEARCH_GUEST_SERVICES, STR_ZOO_RESEARCH_GUEST_SERVICES_TIP },
        { STR_ZOO_RESEARCH_HABITATS, STR_ZOO_RESEARCH_HABITATS_TIP },
        { STR_ZOO_RESEARCH_CATEGORY_ANIMALS, STR_ZOO_RESEARCH_CATEGORY_ANIMALS_TIP },
    };
    for (const auto& [label, tip] : expected)
        EXPECT_EQ(ResearchPriorityTooltip(label), tip) << "label " << label;
    EXPECT_EQ(ResearchPriorityTooltip(kStringIdEmpty), kStringIdNone);
}
