/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "HabitatText.h"

#include "HabitatStringIds.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        StringId KindName(ExhibitKind kind)
        {
            switch (kind)
            {
                case ExhibitKind::water:
                    return STR_ZOO_HABITAT_KIND_WATER;
                case ExhibitKind::aviary:
                    return STR_ZOO_HABITAT_KIND_AVIARY;
                case ExhibitKind::tank:
                    return STR_ZOO_HABITAT_KIND_TANK;
                default:
                    return STR_ZOO_HABITAT_KIND_PEN;
            }
        }

        StringId HaveWaterName(uint16_t have)
        {
            switch (static_cast<WaterHave>(have))
            {
                case WaterHave::trough:
                    return STR_ZOO_HABITAT_HAVE_TROUGH;
                case WaterHave::flooded:
                    return STR_ZOO_HABITAT_HAVE_POND;
                default:
                    return STR_ZOO_HABITAT_HAVE_NOTHING;
            }
        }

        std::string Join(const std::vector<std::string>& parts, const std::string& joiner)
        {
            std::string out;
            for (size_t i = 0; i < parts.size(); i++)
                out += (i == 0 ? "" : (i + 1 == parts.size() ? joiner : std::string(", "))) + parts[i];
            return out;
        }

        std::string KindList(const std::vector<ExhibitKind>& kinds, const HabitatTextNames& names)
        {
            std::vector<std::string> parts;
            for (const auto kind : kinds)
                parts.push_back(names.text(KindName(kind)));
            return Join(parts, " " + names.text(STR_ZOO_HABITAT_OR) + " ");
        }

        // The first kHabitatMaxListedSpecies names joined, and how many more there are.
        std::string SpeciesList(const std::vector<ObjectEntryIndex>& species, const HabitatTextNames& names)
        {
            std::vector<std::string> parts;
            for (size_t i = 0; i < species.size() && i < kHabitatMaxListedSpecies; i++)
                parts.push_back(names.species(species[i]));
            return Join(parts, ", ");
        }

        uint16_t MoreSpecies(const std::vector<ObjectEntryIndex>& species)
        {
            return species.size() > kHabitatMaxListedSpecies ? static_cast<uint16_t>(species.size() - kHabitatMaxListedSpecies)
                                                             : uint16_t{ 0 };
        }

        HabitatLine SpeciesLine(
            StringId plain, StringId withMore, NeedMark mark, const std::vector<ObjectEntryIndex>& species,
            const HabitatTextNames& names)
        {
            const auto more = MoreSpecies(species);
            return more == 0 ? HabitatLine{ plain, mark, { SpeciesList(species, names) }, {} }
                             : HabitatLine{ withMore, mark, { SpeciesList(species, names) }, { more } };
        }

        HabitatLine Line(StringId format, NeedMark mark, std::vector<std::string> strings = {}, std::vector<uint16_t> numbers = {})
        {
            return { format, mark, std::move(strings), std::move(numbers) };
        }

        HabitatLine CardLine(const HabitatNeedRow& row, const HabitatTextNames& names)
        {
            const auto mark = NeedMark::target;
            switch (row.need)
            {
                case HabitatNeed::terrain:
                    return Line(STR_ZOO_HABITAT_CARD_GROUND, mark, { names.surface(row.surface) });
                case HabitatNeed::foliage:
                    return Line(STR_ZOO_HABITAT_CARD_FOLIAGE, mark, {}, { row.wanted });
                case HabitatNeed::shade:
                    return Line(STR_ZOO_HABITAT_CARD_SHADE, mark, {}, { row.wanted });
                case HabitatNeed::water:
                    switch (static_cast<WaterWanted>(row.wanted))
                    {
                        case WaterWanted::none:
                            return Line(STR_ZOO_HABITAT_WATER_NONE, mark);
                        case WaterWanted::flooded:
                            return Line(STR_ZOO_HABITAT_CARD_WATER_FLOODED, mark);
                        default:
                            return Line(STR_ZOO_HABITAT_CARD_WATER_ANY, mark);
                    }
                case HabitatNeed::deepWater:
                    return Line(STR_ZOO_HABITAT_CARD_DEEP_WATER, mark, {}, { row.wanted });
                case HabitatNeed::dryLand:
                    return Line(STR_ZOO_HABITAT_CARD_DRY_LAND, mark, {}, { row.wanted, row.wantedMax });
                case HabitatNeed::group:
                    return Line(STR_ZOO_HABITAT_CARD_GROUP, mark, {}, { row.wanted, row.wantedMax });
                case HabitatNeed::penMates:
                    if (row.anyone)
                        return Line(STR_ZOO_HABITAT_CARD_MATES_ANY, mark);
                    if (row.species.empty())
                        return Line(STR_ZOO_HABITAT_CARD_MATES_NONE, mark);
                    return SpeciesLine(STR_ZOO_HABITAT_CARD_MATES, STR_ZOO_HABITAT_CARD_MATES_MORE, mark, row.species, names);
                case HabitatNeed::exhibitKind:
                    return Line(STR_ZOO_HABITAT_CARD_KINDS, mark, { KindList(row.kinds, names) });
            }
            return {};
        }

        HabitatLine PenLine(const HabitatNeedRow& row, const HabitatTextNames& names)
        {
            const auto mark = row.mark;
            switch (row.need)
            {
                case HabitatNeed::terrain:
                    return Line(STR_ZOO_HABITAT_GROUND, mark, { names.surface(row.surface) }, { row.have });
                case HabitatNeed::foliage:
                    return Line(STR_ZOO_HABITAT_FOLIAGE, mark, {}, { row.wanted, row.have });
                case HabitatNeed::shade:
                    return Line(STR_ZOO_HABITAT_SHADE, mark, {}, { row.wanted, row.have });
                case HabitatNeed::water:
                    switch (static_cast<WaterWanted>(row.wanted))
                    {
                        case WaterWanted::none:
                            return Line(STR_ZOO_HABITAT_WATER_NONE, mark);
                        case WaterWanted::flooded:
                            return Line(STR_ZOO_HABITAT_WATER_FLOODED, mark, { names.text(HaveWaterName(row.have)) });
                        default:
                            return Line(STR_ZOO_HABITAT_WATER_ANY, mark, { names.text(HaveWaterName(row.have)) });
                    }
                case HabitatNeed::deepWater:
                    return Line(STR_ZOO_HABITAT_DEEP_WATER, mark, {}, { row.wanted, row.have });
                case HabitatNeed::dryLand:
                    return Line(STR_ZOO_HABITAT_DRY_LAND, mark, {}, { row.wanted, row.wantedMax, row.have });
                case HabitatNeed::group:
                    return Line(STR_ZOO_HABITAT_GROUP, mark, {}, { row.wanted, row.wantedMax, row.have });
                case HabitatNeed::penMates:
                    if (row.species.empty())
                        return Line(STR_ZOO_HABITAT_MATES_OK, mark);
                    return SpeciesLine(STR_ZOO_HABITAT_MATES_CLASH, STR_ZOO_HABITAT_MATES_CLASH_MORE, mark, row.species, names);
                case HabitatNeed::exhibitKind:
                    return Line(
                        STR_ZOO_HABITAT_EXHIBIT, mark, { KindList(row.kinds, names), names.text(KindName(row.haveKind)) });
            }
            return {};
        }
    } // namespace

    Formatter HabitatLine::formatter() const
    {
        auto ft = Formatter();
        for (const auto& text : strings)
            ft.Add<const char*>(text.c_str());
        for (const auto number : numbers)
            ft.Add<uint16_t>(number);
        return ft;
    }

    HabitatLine DescribeLine(const HabitatNeedRow& row, const HabitatTextNames& names)
    {
        return row.mark == NeedMark::target ? CardLine(row, names) : PenLine(row, names);
    }
} // namespace OpenRCT2::Zoo
