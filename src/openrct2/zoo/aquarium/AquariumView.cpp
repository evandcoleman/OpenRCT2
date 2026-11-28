/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumView.h"

#include "../../localisation/StringIds.h"
#include "AquariumCare.h"
#include "AquariumRide.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        TankSpeciesLookup LookupOf(std::span<const TankSpeciesEntry> species)
        {
            return [species](ObjectEntryIndex index) -> const DisplaySpeciesTraits* {
                const auto it = std::find_if(
                    species.begin(), species.end(), [index](const TankSpeciesEntry& entry) { return entry.index == index; });
                return it == species.end() ? nullptr : &it->traits;
            };
        }

        // The line for one species under a tank: the same checks, in the same order, as AquariumStockAction::Query.
        StockLineView LineFor(const AquariumTank& tank, uint32_t load, const TankSpeciesEntry& species)
        {
            StockLineView line;
            line.species = species.index;
            line.count = CountOf(tank, species.index);
            line.price = species.price;
            line.canRemove = line.count > 0;
            if (!species.invented)
            {
                line.addRefusal = STR_ZOO_SPECIES_NOT_RESEARCHED;
                return line;
            }
            line.addRefusal = StockRefusalMessage(CanStock(tank.kind, load, line.count, species.traits, 1));
            line.canAdd = line.addRefusal == kStringIdNone;
            return line;
        }

        // Every species a tank's page could list (D-3768): those of the house's theme that live in its kind, then the other
        // species of the kind, then the rest, each group in the order given (the page has no names to sort by).
        std::vector<TankSpeciesEntry> LinesFor(
            const AquariumTank& tank, std::span<const TankSpeciesEntry> species, std::optional<HouseTheme> theme)
        {
            const auto rank = [&](const TankSpeciesEntry& entry) {
                if ((entry.traits.kinds & DisplayKindBit(tank.kind)) == 0)
                    return 2;
                return theme.has_value() && (entry.traits.themes & HouseThemeBit(*theme)) != 0 ? 0 : 1;
            };
            std::vector<TankSpeciesEntry> listed(species.begin(), species.end());
            std::stable_sort(listed.begin(), listed.end(), [&rank](const TankSpeciesEntry& a, const TankSpeciesEntry& b) {
                return rank(a) < rank(b);
            });
            return listed;
        }

        // How many pages `total` lines make at `maxLines` a page (an empty list is one empty page).
        size_t PageCountOf(size_t total, size_t maxLines)
        {
            return maxLines == 0 || total <= maxLines ? 1 : (total + maxLines - 1) / maxLines;
        }

        TankRowView RowFor(
            const AquariumTank& tank, std::span<const TankSpeciesEntry> species, const TankSpeciesLookup& lookup,
            size_t maxLines, size_t page, std::optional<HouseTheme> theme)
        {
            const auto& spec = GetTankSpec(tank.kind);
            TankRowView row;
            row.kind = tank.kind;
            row.name = TankKindNameString(tank.kind);
            row.temperature = WaterTemperatureString(spec.temperature);
            row.load = TankLoad(tank, lookup);
            row.capacity = spec.capacity;
            row.water = { tank.water, tank.water < kServiceWaterBelow };
            row.food = { tank.food, tank.food < kServiceFoodBelow };
            if (tank.kind == DisplayKind::octopusDen)
                row.den = TankBarView{ tank.denSecurity, tank.denSecurity < kServiceDenBelow };
            row.welfare = TankWelfare(tank, lookup);
            row.stock = tank.stock;
            const auto listed = LinesFor(tank, species, theme);
            row.totalLines = listed.size();
            row.pageCount = PageCountOf(listed.size(), maxLines);
            row.page = std::min(page, row.pageCount - 1);
            const auto first = std::min(row.page * maxLines, listed.size());
            const auto last = std::min(listed.size(), first + maxLines);
            for (auto i = first; i < last; i++)
                row.lines.push_back(LineFor(tank, row.load, listed[i]));
            return row;
        }

        AquariumFooterView FooterFor(const AquariumRecord* record, const AquariumMoneyInput& money)
        {
            AquariumFooterView footer;
            if (!money.parkHasMoney)
                return footer;
            if (money.ticketPrice > 0)
            {
                footer.kind = AquariumFooter::ticket;
                footer.ticketPrice = money.ticketPrice;
                return footer;
            }
            footer.kind = AquariumFooter::donations;
            if (record != nullptr)
            {
                footer.donations = record->totals.donations;
                footer.visits = record->totals.visits;
            }
            return footer;
        }
    } // namespace

    AquariumView BuildAquariumView(
        const AquariumRecord* record, std::span<const TankSpeciesEntry> species, const AquariumMoneyInput& money,
        std::span<const DisplayKind> kinds, size_t maxLines, size_t page,
        std::optional<HouseTheme> theme)
    {
        AquariumView view;
        const auto lookup = LookupOf(species);
        if (record != nullptr)
        {
            view.rows.reserve(record->tanks.size());
            for (const auto& tank : record->tanks)
                view.rows.push_back(RowFor(tank, species, lookup, maxLines, page, theme));
        }
        view.canAddTank = view.rows.size() < kMaxTanksPerAquarium;
        view.addRefusal = view.canAddTank ? kStringIdNone : STR_ZOO_AQUARIUM_NO_ROOM;
        for (const auto kind : kinds)
        {
            const auto cost = GetTankSpec(kind).cost;
            view.addOptions.push_back({ kind, TankKindNameString(kind), cost, !money.parkHasMoney || money.cash >= cost });
        }
        view.footer = FooterFor(record, money);
        return view;
    }

    StringId TankKindNameString(DisplayKind kind)
    {
        switch (kind)
        {
            case DisplayKind::reef:
                return STR_ZOO_TANK_REEF;
            case DisplayKind::jellyfish:
                return STR_ZOO_TANK_JELLYFISH;
            case DisplayKind::sharkTunnel:
                return STR_ZOO_TANK_SHARK_TUNNEL;
            case DisplayKind::octopusDen:
                return STR_ZOO_TANK_OCTOPUS_DEN;
            case DisplayKind::terrarium:
                return STR_ZOO_DISPLAY_TERRARIUM;
            case DisplayKind::habitatCase:
                return STR_ZOO_DISPLAY_HABITAT_CASE;
            case DisplayKind::nocturnalCase:
                return STR_ZOO_DISPLAY_NOCTURNAL_CASE;
            case DisplayKind::aviaryRoom:
                return STR_ZOO_DISPLAY_AVIARY_ROOM;
            case DisplayKind::count:
                break;
        }
        return kStringIdNone;
    }

    StringId WaterTemperatureString(WaterTemperature temperature)
    {
        switch (temperature)
        {
            case WaterTemperature::tropical:
                return STR_ZOO_WATER_TROPICAL;
            case WaterTemperature::temperate:
                return STR_ZOO_WATER_TEMPERATE;
            case WaterTemperature::cold:
                return STR_ZOO_WATER_COLD;
            case WaterTemperature::count:
                break;
        }
        return kStringIdNone;
    }
} // namespace OpenRCT2::Zoo
