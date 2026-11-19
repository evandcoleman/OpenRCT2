/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>
#include <openrct2-ui/UiStringIds.h>
#include <openrct2/localisation/StringIds.h>

namespace OpenRCT2::Ui::Windows
{
    // Where the research priority checkboxes go (Research window and the Finances research tab, D-1803, D-2803):
    // `rows` rows closed up under the priorities group's caption, the group and the window fitted to them.
    struct ResearchPriorityLayout
    {
        int32_t firstTop{};
        int32_t rowStep{};
        int32_t rowHeight{}; // bottom - top of one checkbox
        int32_t groupBottom{};
        int32_t windowHeight{};

        [[nodiscard]] constexpr int32_t rowTop(size_t row) const
        {
            return firstTop + static_cast<int32_t>(row) * rowStep;
        }
    };

    // The templates' geometry: the first checkbox 12 px below the group's top, rows 13 px apart and 12 px tall, 5 px
    // of padding under the last row and under the group.
    constexpr int32_t kResearchPriorityFirstRowOffset = 12;
    constexpr int32_t kResearchPriorityRowStep = 13;
    constexpr int32_t kResearchPriorityRowHeight = 11;
    constexpr int32_t kResearchPriorityGroupPadding = 5;

    // `groupTop` is the group's live top: the template's plus whatever the title bar pushed it down (Enlarged UI).
    constexpr ResearchPriorityLayout LayoutResearchPriorities(int32_t groupTop, size_t rows)
    {
        ResearchPriorityLayout layout;
        layout.firstTop = groupTop + kResearchPriorityFirstRowOffset;
        layout.rowStep = kResearchPriorityRowStep;
        layout.rowHeight = kResearchPriorityRowHeight;
        const int32_t lastBottom = layout.rowTop(rows == 0 ? 0 : rows - 1) + layout.rowHeight;
        layout.groupBottom = lastBottom + kResearchPriorityGroupPadding;
        layout.windowHeight = layout.groupBottom + kResearchPriorityGroupPadding;
        return layout;
    }

    // A priority checkbox's tooltip for the label it shows (Sim::ResearchCategoryLabel): upstream's tip for upstream's
    // labels, the zoo's matching tip for the zoo's (D-2802, D-2803); kStringIdNone for a label with no tip.
    constexpr StringId ResearchPriorityTooltip(StringId label)
    {
        // clang-format off
        constexpr struct { StringId label; StringId tooltip; } kTooltips[] = {
            { STR_RESEARCH_NEW_TRANSPORT_RIDES,     STR_RESEARCH_NEW_TRANSPORT_RIDES_TIP },
            { STR_RESEARCH_NEW_GENTLE_RIDES,        STR_RESEARCH_NEW_GENTLE_RIDES_TIP },
            { STR_RESEARCH_NEW_ROLLER_COASTERS,     STR_RESEARCH_NEW_ROLLER_COASTERS_TIP },
            { STR_RESEARCH_NEW_THRILL_RIDES,        STR_RESEARCH_NEW_THRILL_RIDES_TIP },
            { STR_RESEARCH_NEW_WATER_RIDES,         STR_RESEARCH_NEW_WATER_RIDES_TIP },
            { STR_RESEARCH_NEW_SHOPS_AND_STALLS,    STR_RESEARCH_NEW_SHOPS_AND_STALLS_TIP },
            { STR_RESEARCH_NEW_SCENERY_AND_THEMING, STR_RESEARCH_NEW_SCENERY_AND_THEMING_TIP },
            { STR_ZOO_RESEARCH_TRANSPORT,           STR_ZOO_RESEARCH_TRANSPORT_TIP },
            { STR_ZOO_RESEARCH_FAMILY_RIDES,        STR_ZOO_RESEARCH_FAMILY_RIDES_TIP },
            { STR_ZOO_RESEARCH_GUEST_SERVICES,      STR_ZOO_RESEARCH_GUEST_SERVICES_TIP },
            { STR_ZOO_RESEARCH_HABITATS,            STR_ZOO_RESEARCH_HABITATS_TIP },
            { STR_ZOO_RESEARCH_CATEGORY_ANIMALS,    STR_ZOO_RESEARCH_CATEGORY_ANIMALS_TIP },
        };
        // clang-format on
        for (const auto& entry : kTooltips)
        {
            if (entry.label == label)
                return entry.tooltip;
        }
        return kStringIdNone;
    }
} // namespace OpenRCT2::Ui::Windows
