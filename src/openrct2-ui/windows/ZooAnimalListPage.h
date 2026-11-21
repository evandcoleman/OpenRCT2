/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <openrct2/Identifiers.h>
#include <openrct2/localisation/StringIdType.h>
#include <openrct2/zoo/presentation/AnimalList.h>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2::Drawing
{
    struct RenderTarget;
}

namespace OpenRCT2::Ui::Windows
{
    // The Animals tab of the rides and stalls list (D-3500): the rows, the stat column, the sort and the search filter.
    // The row model and the sorting live in openrct2/zoo/presentation/AnimalList.h and are tested there; this class
    // adds the text the player reads and draws it. RideList.cpp owns the window and calls in.
    class ZooAnimalListPage
    {
    public:
        // Where the three columns sit inside the scroll area, as the window's headers place them.
        struct Columns
        {
            int32_t nameWidth;
            int32_t penLeft, penWidth;
            int32_t statLeft, statWidth;
        };

        static constexpr size_t kStatCount = static_cast<size_t>(Zoo::AnimalListStat::count);

        // Rebuilds the rows from the park and sorts them. Call when the tab opens and on each periodic update, so
        // animals that are born, sold or moved appear and go.
        void refresh(const std::string& filter);
        // Re-applies the search text without rebuilding.
        void applyFilter(const std::string& filter);

        Zoo::AnimalListStat stat() const;
        void setStat(Zoo::AnimalListStat stat);
        // The column header clicks: the same header again reverses the order.
        void clickStatHeader();
        void clickNameHeader();
        bool isSortedByStat() const;
        bool isReversed() const;

        size_t visibleCount() const;
        // The nth visible row's entity; none past the end.
        std::optional<EntityId> animalAtVisible(int32_t visibleIndex) const;
        // Index into the full row list of the nth visible row, or -1.
        int32_t rowIndexAtVisible(int32_t visibleIndex) const;

        void drawRows(Drawing::RenderTarget& rt, const Columns& columns, int32_t selectedRow, uint8_t rowHeight, bool darken) const;

        static StringId statName(Zoo::AnimalListStat stat);

    private:
        struct Entry
        {
            Zoo::AnimalListRow row;
            std::string speciesName;
            std::string name; // "Capybara 12", what the search matches
            bool visible{ true };
        };

        enum class SortKey : uint8_t
        {
            stat,
            name,
        };

        void sort();

        std::vector<Entry> _entries;
        Zoo::AnimalListStat _stat{ Zoo::AnimalListStat::welfare };
        SortKey _key{ SortKey::stat };
        bool _reversed{ false };
    };
} // namespace OpenRCT2::Ui::Windows
