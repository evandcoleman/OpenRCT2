/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAnimalListPage.h"

#include "../zoo/ZooUiStringIds.h"

#include <algorithm>
#include <unordered_map>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/String.hpp>
#include <openrct2/drawing/FilterPaletteIds.h>
#include <openrct2/drawing/Rectangle.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/drawing/Text.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2::Drawing;
using namespace OpenRCT2::Zoo;

namespace OpenRCT2::Ui::Windows
{
    namespace
    {
        constexpr int32_t kMaxPercent = 100;

        const AnimalObject* SpeciesObject(ObjectEntryIndex index)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        }

        std::string SpeciesNameOf(ObjectEntryIndex index)
        {
            const auto* species = SpeciesObject(index);
            return species != nullptr ? std::string(species->GetName()) : std::string("?");
        }

        uint16_t Percent(uint8_t need)
        {
            return static_cast<uint16_t>((need * kMaxPercent) / 255);
        }

        // The stat cell: its format string and the arguments after it.
        void AddStatCell(Formatter& ft, const AnimalListRow& row, AnimalListStat stat)
        {
            switch (stat)
            {
                case AnimalListStat::welfare:
                    ft.Add<StringId>(STR_ZOO_ANIMAL_LIST_PERCENT);
                    ft.Add<uint16_t>(Percent(row.welfare));
                    break;
                case AnimalListStat::health:
                    ft.Add<StringId>(STR_ZOO_ANIMAL_LIST_PERCENT);
                    ft.Add<uint16_t>(Percent(row.health));
                    break;
                case AnimalListStat::hunger:
                    ft.Add<StringId>(STR_ZOO_ANIMAL_LIST_PERCENT);
                    ft.Add<uint16_t>(Percent(row.fullness));
                    break;
                case AnimalListStat::age:
                    ft.Add<StringId>(row.hasLifecycle ? STR_ZOO_ANIMAL_LIST_AGE_DAYS : STR_ZOO_ANIMAL_LIST_NONE);
                    ft.Add<uint16_t>(row.ageDays);
                    break;
                case AnimalListStat::sex:
                    ft.Add<StringId>(
                        !row.hasLifecycle                  ? STR_ZOO_ANIMAL_LIST_NONE
                            : row.sex == AnimalSex::female ? STR_ZOO_ANIMAL_LIST_SEX_FEMALE
                                                           : STR_ZOO_ANIMAL_LIST_SEX_MALE);
                    break;
                case AnimalListStat::status:
                    ft.Add<StringId>(
                        row.status == AnimalListStatus::pregnant        ? STR_ZOO_ANIMAL_LIST_PREGNANT
                            : row.status == AnimalListStatus::juvenile ? STR_ZOO_ANIMAL_LIST_JUVENILE
                                                                       : STR_ZOO_ANIMAL_LIST_ADULT);
                    break;
                case AnimalListStat::count:
                    ft.Add<StringId>(STR_ZOO_ANIMAL_LIST_NONE);
                    break;
            }
        }
    } // namespace

    StringId ZooAnimalListPage::statName(AnimalListStat stat)
    {
        switch (stat)
        {
            case AnimalListStat::welfare:
                return STR_ZOO_ANIMAL_LIST_STAT_WELFARE;
            case AnimalListStat::health:
                return STR_ZOO_ANIMAL_LIST_STAT_HEALTH;
            case AnimalListStat::hunger:
                return STR_ZOO_ANIMAL_LIST_STAT_HUNGER;
            case AnimalListStat::age:
                return STR_ZOO_ANIMAL_LIST_STAT_AGE;
            case AnimalListStat::sex:
                return STR_ZOO_ANIMAL_LIST_STAT_SEX;
            case AnimalListStat::status:
            case AnimalListStat::count:
                break;
        }
        return STR_ZOO_ANIMAL_LIST_STAT_STATUS;
    }

    void ZooAnimalListPage::refresh(const std::string& filter)
    {
        const auto rows = BuildAnimalList(GetZooState(getGameState()).enclosures, SpeciesObject);
        _entries.clear();
        _entries.reserve(rows.size());
        for (const auto& row : rows)
        {
            Entry entry{ row, SpeciesNameOf(row.species), {}, true };
            entry.name = FormatStringID(
                STR_ZOO_ANIMAL_NAME, entry.speciesName.c_str(), static_cast<int32_t>(row.id.ToUnderlying()));
            _entries.push_back(std::move(entry));
        }
        applyFilter(filter);
        sort();
    }

    void ZooAnimalListPage::applyFilter(const std::string& filter)
    {
        for (auto& entry : _entries)
            entry.visible = filter.empty() || String::contains(u8string_view(entry.name), filter, true);
    }

    void ZooAnimalListPage::sort()
    {
        if (_key == SortKey::name)
        {
            std::stable_sort(_entries.begin(), _entries.end(), [](const Entry& a, const Entry& b) {
                return String::logicalCmp(a.name.c_str(), b.name.c_str()) < 0;
            });
        }
        else
        {
            // The model sorts its rows (worst first); the entries follow that order.
            std::vector<AnimalListRow> rows;
            std::unordered_map<uint16_t, size_t> entryOfId;
            for (size_t i = 0; i < _entries.size(); i++)
            {
                rows.push_back(_entries[i].row);
                entryOfId[_entries[i].row.id.ToUnderlying()] = i;
            }
            SortAnimalList(rows, _stat);
            std::vector<Entry> ordered;
            ordered.reserve(_entries.size());
            for (const auto& row : rows)
                ordered.push_back(std::move(_entries[entryOfId.at(row.id.ToUnderlying())]));
            _entries = std::move(ordered);
        }
        if (_reversed)
            std::reverse(_entries.begin(), _entries.end());
    }

    AnimalListStat ZooAnimalListPage::stat() const
    {
        return _stat;
    }

    void ZooAnimalListPage::setStat(AnimalListStat stat)
    {
        _stat = stat;
        if (_key == SortKey::stat)
            sort();
    }

    void ZooAnimalListPage::clickStatHeader()
    {
        if (_key == SortKey::stat)
        {
            _reversed = !_reversed;
        }
        else
        {
            _key = SortKey::stat;
            _reversed = false;
        }
        sort();
    }

    void ZooAnimalListPage::clickNameHeader()
    {
        if (_key == SortKey::name)
        {
            _reversed = !_reversed;
        }
        else
        {
            _key = SortKey::name;
            _reversed = false;
        }
        sort();
    }

    bool ZooAnimalListPage::isSortedByStat() const
    {
        return _key == SortKey::stat;
    }

    bool ZooAnimalListPage::isReversed() const
    {
        return _reversed;
    }

    size_t ZooAnimalListPage::visibleCount() const
    {
        return static_cast<size_t>(std::count_if(_entries.begin(), _entries.end(), [](const Entry& e) { return e.visible; }));
    }

    int32_t ZooAnimalListPage::rowIndexAtVisible(int32_t visibleIndex) const
    {
        auto seen = 0;
        for (size_t i = 0; i < _entries.size(); i++)
        {
            if (!_entries[i].visible)
                continue;
            if (seen == visibleIndex)
                return static_cast<int32_t>(i);
            seen++;
        }
        return -1;
    }

    std::optional<EntityId> ZooAnimalListPage::animalAtVisible(int32_t visibleIndex) const
    {
        const auto index = rowIndexAtVisible(visibleIndex);
        if (index < 0)
            return std::nullopt;
        return _entries[static_cast<size_t>(index)].row.id;
    }

    void ZooAnimalListPage::drawRows(
        RenderTarget& rt, const Columns& columns, int32_t selectedRow, uint8_t rowHeight, bool darken) const
    {
        auto y = 0;
        for (size_t i = 0; i < _entries.size(); i++)
        {
            const auto& entry = _entries[i];
            if (!entry.visible)
                continue;

            StringId format = STR_BLACK_STRING;
            if (static_cast<int32_t>(i) == selectedRow)
            {
                if (darken)
                    Rectangle::filter(rt, { 0, y, 800, y + rowHeight - 1 }, FilterPaletteID::paletteDarken1);
                format = STR_WINDOW_COLOUR_2_STRINGID;
            }

            auto ft = Formatter();
            ft.Add<StringId>(STR_ZOO_ANIMAL_NAME);
            ft.Add<const char*>(entry.speciesName.c_str());
            ft.Add<int32_t>(static_cast<int32_t>(entry.row.id.ToUnderlying()));
            drawTextEllipsised(rt, { 0, y - 1 }, columns.nameWidth, format, ft);

            ft = Formatter();
            if (entry.row.pen.IsNull())
            {
                ft.Add<StringId>(STR_ZOO_ANIMAL_LIST_NONE);
            }
            else
            {
                ft.Add<StringId>(STR_ZOO_ANIMAL_LIST_PEN);
                ft.Add<uint16_t>(static_cast<uint16_t>(entry.row.pen.ToUnderlying() + 1));
            }
            drawTextEllipsised(rt, { columns.penLeft, y - 1 }, columns.penWidth, format, ft);

            ft = Formatter();
            AddStatCell(ft, entry.row, _stat);
            drawTextEllipsised(rt, { columns.statLeft, y - 1 }, columns.statWidth, format, ft);

            y += rowHeight;
        }
    }
} // namespace OpenRCT2::Ui::Windows
