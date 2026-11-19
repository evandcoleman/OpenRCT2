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
