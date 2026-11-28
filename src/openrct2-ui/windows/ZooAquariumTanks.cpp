/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAquariumTanks.h"

#include <openrct2-ui/interface/Dropdown.h>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/drawing/ColourMap.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/Rectangle.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/drawing/Text.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/object/ObjectList.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/RideObject.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AquariumStockAction.h>
#include <openrct2/zoo/actions/AquariumTankAddAction.h>
#include <openrct2/zoo/actions/AquariumTankRemoveAction.h>
#include <openrct2/zoo/aquarium/AquariumRide.h>
#include <openrct2/zoo/aquarium/AquariumView.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/research/AnimalResearch.h>

#include <algorithm>

using namespace OpenRCT2::Drawing;
using namespace OpenRCT2::Zoo;

namespace OpenRCT2::Ui::Windows::ZooTanks
{
    namespace
    {
        // Row layout, from the row's left edge.
        constexpr int32_t kIconX = 3;
        constexpr int32_t kNameX = 31;
        constexpr int32_t kNameWidth = 115;
        constexpr int32_t kBarLabelX = 146;
        constexpr int32_t kBarX = 180; // room for "Water" in the small font
        constexpr int32_t kBarWidth = 76;
        constexpr int32_t kBarHeight = 7;
        constexpr int32_t kBarStep = 8;
        constexpr int32_t kStockX = 262;
        constexpr int32_t kStockStep = 44;
        constexpr size_t kStockIconsPerRow = 2;
        constexpr int32_t kWelfareX = 354;

        const AnimalObject* SpeciesObject(ObjectEntryIndex index)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        }

        // The species that can live in a display of one of the house's kinds (M26): an aquarium lists its tank species
        // only, a reptile house the animals with terrarium or habitat case blocks.
        std::vector<TankSpeciesEntry> LoadedDisplaySpecies(DisplayKindSet houseKinds)
        {
            std::vector<TankSpeciesEntry> species;
            const auto count = getObjectEntryGroupCount(ObjectType::animal);
            for (size_t i = 0; i < count; i++)
            {
                const auto index = static_cast<ObjectEntryIndex>(i);
                const auto* object = SpeciesObject(index);
                if (object == nullptr || !object->getSpecies().display.has_value()
                    || (object->getSpecies().display->kinds & houseKinds) == 0)
                    continue;
                species.push_back(
                    { index, *object->getSpecies().display, IsSpeciesAvailable(getGameState(), index),
                      object->getSpecies().price });
            }
            return species;
        }

        AquariumView ViewOf(const Ride& ride, size_t speciesPage)
        {
            auto& gameState = getGameState();
            const auto kinds = HouseDisplayKinds(ride);
            DisplayKindSet houseKinds = 0;
            for (const auto kind : kinds)
                houseKinds = static_cast<DisplayKindSet>(houseKinds | DisplayKindBit(kind));
            const auto species = LoadedDisplaySpecies(houseKinds);
            const AquariumMoneyInput money{ .parkHasMoney = !gameState.park.flags.has(ParkFlag::noMoney),
                                            .cash = gameState.park.cash,
                                            .ticketPrice = RideGetPrice(ride) };
            return BuildAquariumView(
                GetZooState(gameState).aquariums.find(ride.id), species, money, kinds, kMaxStockLines, speciesPage,
                HouseThemeOf(ride));
        }

        // A house object's display icons are its last images, one per display kind it holds, in the theme's order
        // (D-3419, M26). Undefined for a kind the house does not hold.
        ImageIndex TankIcon(const Ride& ride, DisplayKind kind)
        {
            const auto* object = GetContext()->GetObjectManager().GetLoadedObject<RideObject>(ride.subtype);
            const auto* entry = GetRideEntryByIndex(ride.subtype);
            const auto position = HouseDisplayKindPosition(ride, kind);
            const auto count = HouseDisplayKinds(ride).size();
            if (object == nullptr || entry == nullptr || !position.has_value() || object->GetNumImages() < count)
                return kImageIndexUndefined;
            return entry->images_offset + object->GetNumImages() - static_cast<uint32_t>(count)
                + static_cast<uint32_t>(*position);
        }

        ImageIndex SpeciesIcon(ObjectEntryIndex species)
        {
            const auto* object = SpeciesObject(species);
            return object == nullptr ? kImageIndexUndefined : object->getIconImage();
        }

        StringId SpeciesName(ObjectEntryIndex species)
        {
            const auto* object = SpeciesObject(species);
            return object == nullptr ? kStringIdNone : object->getNameStringId();
        }

        // Upstream ride-window pages colour their text in the string ({BLACK} values). Default-coloured text on the ride
        // window's page reads pale, so every line is wrapped in black; the small bar and welfare labels too, since the
        // window's second colour is pale pink at that size (D-3454).
        Formatter Black(StringId id)
        {
            auto ft = Formatter();
            ft.Add<StringId>(id);
            return ft;
        }

        void DrawLabel(RenderTarget& rt, const ScreenCoordsXY& at, StringId label)
        {
            auto ft = Formatter();
            ft.Add<StringId>(label);
            drawText(rt, at, STR_BLACK_STRING, ft, { FontStyle::small });
        }

        void DrawBlackString(RenderTarget& rt, const ScreenCoordsXY& at, int32_t width, const std::string& text)
        {
            auto ft = Formatter();
            ft.Add<StringId>(STR_STRING);
            ft.Add<const char*>(text.c_str());
            drawTextEllipsised(rt, at, width, STR_BLACK_STRING, ft);
        }

        void DrawIcon(RenderTarget& rt, ImageIndex image, const ScreenCoordsXY& at)
        {
            if (image != kImageIndexUndefined)
                GfxDrawSprite(rt, ImageId(image), at);
        }

        void DrawBar(RenderTarget& rt, WindowBase& w, const ScreenCoordsXY& at, const TankBarView& bar)
        {
            Rectangle::fillInset(
                rt, { at, at + ScreenCoordsXY{ kBarWidth - 1, kBarHeight - 1 } }, w.colours[1], Rectangle::BorderStyle::inset,
                Rectangle::FillBrightness::light, Rectangle::FillMode::none);
            const int32_t fill = (kBarWidth - 3) * bar.level / kTankFull;
            if (fill > 0)
            {
                Rectangle::fillInset(
                    rt, { at + ScreenCoordsXY{ 1, 1 }, at + ScreenCoordsXY{ fill + 1, kBarHeight - 2 } },
                    { bar.low ? Colour::brightRed : Colour::brightGreen });
            }
        }

        void DrawRow(RenderTarget& rt, WindowBase& w, const Ride& ride, const TankRowView& row, int32_t index)
        {
            const auto top = w.windowPos + ScreenCoordsXY{ 5, kRowsTop + kRowHeight * index };
            DrawIcon(rt, TankIcon(ride, row.kind), top + ScreenCoordsXY{ kIconX, 1 });

            drawTextEllipsised(rt, top + ScreenCoordsXY{ kNameX, 3 }, kNameWidth, STR_BLACK_STRING, Black(row.name));
            auto ft = Black(STR_ZOO_TANK_ROW_DETAIL);
            ft.Add<StringId>(row.temperature);
            ft.Add<uint32_t>(row.load);
            ft.Add<uint16_t>(row.capacity);
            drawTextEllipsised(rt, top + ScreenCoordsXY{ kNameX, 14 }, kNameWidth, STR_BLACK_STRING, ft);

            struct Labelled
            {
                StringId label;
                const TankBarView* bar;
            };
            const Labelled bars[] = { { STR_ZOO_TANK_BAR_WATER, &row.water },
                                      { STR_ZOO_TANK_BAR_FOOD, &row.food },
                                      { STR_ZOO_TANK_BAR_DEN, row.den.has_value() ? &*row.den : nullptr } };
            for (int32_t i = 0; i < 3; i++)
            {
                if (bars[i].bar == nullptr)
                    continue;
                const auto y = 3 + kBarStep * i;
                DrawLabel(rt, top + ScreenCoordsXY{ kBarLabelX, y - 1 }, bars[i].label);
                DrawBar(rt, w, top + ScreenCoordsXY{ kBarX, y }, *bars[i].bar);
            }

            for (size_t i = 0; i < row.stock.size() && i < kStockIconsPerRow; i++)
            {
                const auto at = top + ScreenCoordsXY{ kStockX + kStockStep * static_cast<int32_t>(i), 4 };
                DrawIcon(rt, SpeciesIcon(row.stock[i].species), at);
                auto count = Black(STR_ZOO_TANK_STOCK_COUNT);
                count.Add<uint16_t>(row.stock[i].count);
                drawText(rt, at + ScreenCoordsXY{ 21, 6 }, STR_BLACK_STRING, count);
            }

            DrawLabel(rt, top + ScreenCoordsXY{ kWelfareX, 3 }, STR_ZOO_TANK_WELFARE);
            if (row.welfare.has_value())
            {
                auto welfare = Black(STR_ZOO_TANK_WELFARE_VALUE);
                welfare.Add<uint16_t>(static_cast<uint16_t>(*row.welfare * 100 / kTankFull));
                drawText(rt, top + ScreenCoordsXY{ kWelfareX, 13 }, STR_BLACK_STRING, welfare);
            }
        }

        // The text of one stock line, and whether it reads as refused (drawn greyed).
        std::pair<std::string, bool> StockLineText(const StockLineView& line)
        {
            if (line.canAdd || line.count > 0)
            {
                auto ft = Formatter();
                ft.Add<StringId>(SpeciesName(line.species));
                ft.Add<uint16_t>(line.count);
                ft.Add<money64>(line.price);
                return { FormatStringIDLegacy(STR_ZOO_TANK_STOCK_LINE, ft.Data()), false };
            }
            auto ft = Formatter();
            ft.Add<StringId>(SpeciesName(line.species));
            ft.Add<StringId>(line.addRefusal);
            return { FormatStringIDLegacy(STR_ZOO_TANK_STOCK_REFUSED, ft.Data()), true };
        }

        std::string FooterText(const AquariumFooterView& footer)
        {
            auto ft = Formatter();
            switch (footer.kind)
            {
                case AquariumFooter::noMoney:
                    return {};
                case AquariumFooter::ticket:
                    ft.Add<money64>(footer.ticketPrice);
                    return FormatStringIDLegacy(STR_ZOO_AQUARIUM_FOOTER_TICKET, ft.Data());
                case AquariumFooter::donations:
                    ft.Add<money64>(footer.donations);
                    ft.Add<uint32_t>(footer.visits);
                    return FormatStringIDLegacy(STR_ZOO_AQUARIUM_FOOTER_DONATIONS, ft.Data());
            }
            return {};
        }

        std::string StockHeaderText(const AquariumView& view, uint8_t selected)
        {
            if (view.rows.empty())
                return FormatStringIDLegacy(STR_ZOO_AQUARIUM_NO_TANKS, nullptr);
            auto ft = Formatter();
            ft.Add<uint16_t>(static_cast<uint16_t>(selected + 1));
            ft.Add<StringId>(view.rows[selected].name);
            return FormatStringIDLegacy(STR_ZOO_TANK_STOCK_HEADER, ft.Data());
        }

        // "Page 2 of 3": which page of its species a display's list shows.
        std::string PageText(const TankRowView& row)
        {
            auto ft = Formatter();
            ft.Add<uint16_t>(static_cast<uint16_t>(row.page + 1));
            ft.Add<uint16_t>(static_cast<uint16_t>(row.pageCount));
            return FormatStringIDLegacy(STR_ZOO_TANK_PAGE, ft.Data());
        }

        uint8_t Clamped(const AquariumView& view, uint8_t selected)
        {
            return view.rows.empty() ? 0 : std::min<uint8_t>(selected, static_cast<uint8_t>(view.rows.size() - 1));
        }
    } // namespace

    bool HasTanksPage(RideId ride)
    {
        return GetAquarium(ride) != nullptr;
    }

    ImageId TabImage(RideId rideId)
    {
        const auto* ride = GetAquarium(rideId);
        const auto kinds = ride == nullptr ? std::vector<DisplayKind>{} : HouseDisplayKinds(*ride);
        const auto image = kinds.empty() ? kImageIndexUndefined : TankIcon(*ride, kinds.front());
        return image == kImageIndexUndefined ? ImageId() : ImageId(image);
    }

    void OnPrepareDraw(WindowBase& w, RideId rideId, PageState& state, WidgetIndex first)
    {
        const auto* ride = GetAquarium(rideId);
        if (ride == nullptr)
            return;
        const auto view = ViewOf(*ride, state.speciesPage);
        state.selectedTank = Clamped(view, state.selectedTank);
        for (size_t i = 0; i < kMaxTanksPerAquarium; i++)
        {
            const auto widget = static_cast<WidgetIndex>(first + kRowFirst + i);
            w.widgets[widget].setHidden(i >= view.rows.size());
            widgetSetPressed(w, widget, i == state.selectedTank && i < view.rows.size());
        }
        const auto* row = view.rows.empty() ? nullptr : &view.rows[state.selectedTank];
        state.speciesPage = row == nullptr ? 0 : static_cast<uint8_t>(row->page);
        const bool paged = row != nullptr && row->pageCount > 1;
        for (const auto button : { kPagePrev, kPageNext })
            w.widgets[first + button].setHidden(!paged);
        widgetSetDisabled(w, first + kPagePrev, !paged || row->page == 0);
        widgetSetDisabled(w, first + kPageNext, !paged || row->page + 1 >= row->pageCount);
        for (size_t line = 0; line < kMaxStockLines; line++)
        {
            const auto minus = static_cast<WidgetIndex>(first + kStockFirst + 2 * line);
            const bool shown = row != nullptr && line < row->lines.size();
            w.widgets[minus].setHidden(!shown);
            w.widgets[minus + 1].setHidden(!shown);
            widgetSetDisabled(w, minus, !shown || !row->lines[line].canRemove);
            widgetSetDisabled(w, minus + 1, !shown || !row->lines[line].canAdd);
        }
        widgetSetDisabled(w, first + kAddTank, !view.canAddTank);
        widgetSetDisabled(w, first + kRemoveTank, view.rows.empty());
    }

    void OnDraw(WindowBase& w, RenderTarget& rt, RideId rideId, const PageState& state, WidgetIndex first)
    {
        const auto* ride = GetAquarium(rideId);
        if (ride == nullptr)
            return;
        const auto view = ViewOf(*ride, state.speciesPage);
        const auto selected = Clamped(view, state.selectedTank);
        for (size_t i = 0; i < view.rows.size(); i++)
            DrawRow(rt, w, *ride, view.rows[i], static_cast<int32_t>(i));

        const auto left = w.windowPos.x + 8;
        const bool paged = !view.rows.empty() && view.rows[selected].pageCount > 1;
        DrawBlackString(
            rt, { left, w.windowPos.y + kStockHeaderTop }, kPageSize.width - (paged ? 160 : 16),
            StockHeaderText(view, selected));
        if (paged)
            DrawBlackString(
                rt, { w.windowPos.x + kPageSize.width - 150, w.windowPos.y + kStockHeaderTop }, 90,
                PageText(view.rows[selected]));
        if (!view.rows.empty())
        {
            const auto& lines = view.rows[selected].lines;
            for (size_t i = 0; i < lines.size() && i < kMaxStockLines; i++)
            {
                const auto top = w.windowPos.y + kStockTop + kStockLineHeight * static_cast<int32_t>(i);
                DrawIcon(rt, SpeciesIcon(lines[i].species), { left, top + 1 });
                const auto [text, refused] = StockLineText(lines[i]);
                // a species this tank cannot hold stays greyed, as a disabled line
                if (refused)
                    drawTextEllipsised(
                        rt, { left + 24, top + 6 }, kPageSize.width - 90, text,
                        TextPaint{ w.colours[1].withFlag(ColourFlag::inset, true) });
                else
                    DrawBlackString(rt, { left + 24, top + 6 }, kPageSize.width - 90, text);
            }
        }
        const auto footer = FooterText(view.footer);
        if (!footer.empty())
            DrawBlackString(rt, { left, w.windowPos.y + kFooterTop }, kPageSize.width - 16, footer);
    }

    void OnMouseUp(WindowBase& w, RideId rideId, PageState& state, WidgetIndex widget, WidgetIndex first)
    {
        const auto* ride = GetAquarium(rideId);
        if (ride == nullptr || widget < first)
            return;
        const auto local = static_cast<int32_t>(widget - first);
        if (local < kStockFirst)
        {
            state.selectedTank = static_cast<uint8_t>(local - kRowFirst);
            state.speciesPage = 0;
            w.invalidate();
            return;
        }
        if (local < kAddTank)
        {
            // The lines are those of the page on screen: the page in the state is the one the view was drawn from.
            const auto view = ViewOf(*ride, state.speciesPage);
            const auto selected = Clamped(view, state.selectedTank);
            const auto line = static_cast<size_t>((local - kStockFirst) / 2);
            if (view.rows.empty() || line >= view.rows[selected].lines.size())
                return;
            const int16_t delta = (local - kStockFirst) % 2 == 0 ? -1 : 1;
            auto action = AquariumStockAction(rideId, selected, view.rows[selected].lines[line].species, delta);
            GameActions::Execute(&action, getGameState());
            return;
        }
        if (local == kPagePrev || local == kPageNext)
        {
            const auto view = ViewOf(*ride, state.speciesPage);
            if (view.rows.empty())
                return;
            const auto& row = view.rows[Clamped(view, state.selectedTank)];
            const auto next = local == kPageNext ? std::min(row.page + 1, row.pageCount - 1) : (row.page == 0 ? 0 : row.page - 1);
            state.speciesPage = static_cast<uint8_t>(next);
            w.invalidate();
            return;
        }
        if (local == kRemoveTank)
        {
            auto action = AquariumTankRemoveAction(rideId, state.selectedTank);
            GameActions::Execute(&action, getGameState());
        }
    }

    void OnMouseDown(WindowBase& w, RideId rideId, PageState&, WidgetIndex widget, WidgetIndex first)
    {
        const auto* ride = GetAquarium(rideId);
        if (ride == nullptr || widget != first + kAddTank)
            return;
        const auto view = ViewOf(*ride, 0);
        const auto& button = w.widgets[widget];
        WindowDropdownShowTextCustomWidth(
            { w.windowPos.x + button.left, w.windowPos.y + button.top }, button.height(), w.colours[1], 0,
            { Dropdown::Flag::autoClose }, static_cast<int32_t>(view.addOptions.size()), button.width());
        for (size_t i = 0; i < view.addOptions.size(); i++)
        {
            Formatter ft;
            ft.Add<StringId>(view.addOptions[i].name);
            ft.Add<money64>(view.addOptions[i].cost);
            gDropdown.items[i] = Dropdown::MenuLabel(STR_ZOO_TANK_ADD_OPTION, ft);
            gDropdown.items[i].setDisabled(!view.addOptions[i].affordable);
        }
    }

    void OnDropdown(WindowBase& w, RideId rideId, PageState& state, WidgetIndex widget, int32_t selected, WidgetIndex first)
    {
        const auto* ride = GetAquarium(rideId);
        if (ride == nullptr || widget != first + kAddTank || selected < 0)
            return;
        const auto view = ViewOf(*ride, 0);
        if (static_cast<size_t>(selected) >= view.addOptions.size())
            return;
        // Select the new display: it goes at the end of the list.
        state.selectedTank = static_cast<uint8_t>(view.rows.size());
        state.speciesPage = 0;
        auto action = AquariumTankAddAction(rideId, view.addOptions[selected].kind);
        GameActions::Execute(&action, getGameState());
        w.invalidate();
    }

    std::vector<std::string> PageText(RideId rideId, const PageState& state)
    {
        std::vector<std::string> lines;
        const auto* ride = GetAquarium(rideId);
        if (ride == nullptr)
            return lines;
        const auto view = ViewOf(*ride, state.speciesPage);
        const auto selected = Clamped(view, state.selectedTank);
        for (const auto& row : view.rows)
        {
            std::string text = FormatStringIDLegacy(row.name, nullptr);
            for (const auto& stock : row.stock)
            {
                text += " " + FormatStringIDLegacy(SpeciesName(stock.species), nullptr) + " x"
                    + std::to_string(stock.count);
            }
            text += " water " + std::to_string(row.water.level) + " food " + std::to_string(row.food.level);
            if (row.welfare.has_value())
                text += " welfare " + std::to_string(*row.welfare);
            lines.push_back(std::move(text));
        }
        lines.push_back(StockHeaderText(view, selected));
        if (!view.rows.empty() && view.rows[selected].pageCount > 1)
            lines.push_back(PageText(view.rows[selected]));
        if (!view.rows.empty())
        {
            for (const auto& line : view.rows[selected].lines)
                lines.push_back(StockLineText(line).first);
        }
        lines.push_back(FooterText(view.footer));
        return lines;
    }
} // namespace OpenRCT2::Ui::Windows::ZooTanks
