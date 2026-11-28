/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// The aquarium's "Tanks" page on the ride window (M24b, D-3418). Ride.cpp appends the page and its tab; everything the
// page shows and does lives here, laid out from the pure view model (zoo/aquarium/AquariumView.h).

#include <openrct2-ui/interface/Widget.h>
#include <openrct2/Identifiers.h>
#include <openrct2/drawing/ImageId.hpp>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/zoo/aquarium/AquariumRules.h>

#include <cstdint>
#include <string>
#include <vector>

namespace OpenRCT2
{
    struct WindowBase;
}

namespace OpenRCT2::Drawing
{
    struct RenderTarget;
}

namespace OpenRCT2::Ui::Windows::ZooTanks
{
    // The page's size: wider than the other ride pages, so a row fits the icon, name, bars, stock and welfare.
    constexpr ScreenSize kPageSize{ 420, 358 };

    constexpr int32_t kRowsTop = 47;
    constexpr int32_t kRowHeight = 28;
    constexpr int32_t kStockHeaderTop = kRowsTop + kRowHeight * Zoo::kMaxTanksPerAquarium + 4;
    constexpr int32_t kStockTop = kStockHeaderTop + 12;
    constexpr int32_t kStockLineHeight = 22;
    // A page of the species list has room for this many lines; a display with more species has more pages (M27).
    constexpr size_t kMaxStockLines = 4;
    constexpr int32_t kButtonsTop = kStockTop + kStockLineHeight * static_cast<int32_t>(kMaxStockLines) + 4;
    constexpr int32_t kFooterTop = kButtonsTop + 18;

    // The page's own widgets, after the ride window's main widgets: one per row, a minus and a plus per stock line,
    // the add and remove buttons.
    enum PageWidget : uint8_t
    {
        kRowFirst = 0,
        kStockFirst = kRowFirst + Zoo::kMaxTanksPerAquarium, // minus, plus for line 0, then line 1, ...
        kAddTank = kStockFirst + 2 * kMaxStockLines,
        kRemoveTank,
        kPagePrev, // M27: the species pages, when a display has more species than the page has lines
        kPageNext,
        kPageWidgetCount,
    };

    namespace Detail
    {
        constexpr Widget Row(int32_t index)
        {
            return makeWidget(
                { 5, kRowsTop + kRowHeight * index }, { kPageSize.width - 10, kRowHeight - 1 }, WidgetType::flatBtn,
                WindowColour::secondary, kWidgetContentEmpty, STR_ZOO_TANK_ROW_TIP);
        }
        constexpr Widget Minus(int32_t line)
        {
            return makeWidget(
                { kPageSize.width - 52, kStockTop + kStockLineHeight * line + 3 }, { 20, 14 }, WidgetType::button,
                WindowColour::secondary, STR_ZOO_TANK_MINUS, STR_ZOO_TANK_STOCK_REMOVE_TIP);
        }
        constexpr Widget PageButton(int32_t x, StringId label, StringId tip)
        {
            return makeWidget(
                { x, kStockHeaderTop - 3 }, { 20, 14 }, WidgetType::button, WindowColour::secondary, label, tip);
        }
        constexpr Widget Plus(int32_t line)
        {
            return makeWidget(
                { kPageSize.width - 30, kStockTop + kStockLineHeight * line + 3 }, { 20, 14 }, WidgetType::button,
                WindowColour::secondary, STR_ZOO_TANK_PLUS, STR_ZOO_TANK_STOCK_ADD_TIP);
        }
    } // namespace Detail

    // clang-format off
    constexpr auto kWidgets = makeWidgets(
        Detail::Row(0), Detail::Row(1), Detail::Row(2), Detail::Row(3), Detail::Row(4), Detail::Row(5),
        Detail::Minus(0), Detail::Plus(0), Detail::Minus(1), Detail::Plus(1),
        Detail::Minus(2), Detail::Plus(2), Detail::Minus(3), Detail::Plus(3),
        makeWidget({ 5, kButtonsTop }, { 200, 14 }, WidgetType::button, WindowColour::secondary, STR_ZOO_TANK_ADD,
                   STR_ZOO_TANK_ADD_TIP),
        makeWidget({ kPageSize.width - 205, kButtonsTop }, { 200, 14 }, WidgetType::button, WindowColour::secondary,
                   STR_ZOO_TANK_REMOVE, STR_ZOO_TANK_REMOVE_TIP),
        Detail::PageButton(kPageSize.width - 52, STR_ZOO_TANK_PAGE_PREV, STR_ZOO_TANK_PAGE_PREV_TIP),
        Detail::PageButton(kPageSize.width - 30, STR_ZOO_TANK_PAGE_NEXT, STR_ZOO_TANK_PAGE_NEXT_TIP)
    );
    // clang-format on
    static_assert(kWidgets.size() == kPageWidgetCount);

    // Per-window state: which tank's stock the page shows, and which page of its species (M27; it goes back to the first
    // when another tank is selected, and is clamped to the last page the view has).
    struct PageState
    {
        uint8_t selectedTank{};
        uint8_t speciesPage{};
    };

    // Whether the ride window shows the Tanks tab for this ride.
    [[nodiscard]] bool HasTanksPage(RideId ride);
    // The tab's picture: the reef tank icon, or an empty image when the aquarium object has no icons.
    [[nodiscard]] ImageId TabImage(RideId ride);

    // `first` is the window's index of the page's first widget (kRowFirst).
    void OnPrepareDraw(WindowBase& w, RideId ride, PageState& state, WidgetIndex first);
    void OnDraw(WindowBase& w, Drawing::RenderTarget& rt, RideId ride, const PageState& state, WidgetIndex first);
    void OnMouseUp(WindowBase& w, RideId ride, PageState& state, WidgetIndex widget, WidgetIndex first);
    void OnMouseDown(WindowBase& w, RideId ride, PageState& state, WidgetIndex widget, WidgetIndex first);
    void OnDropdown(WindowBase& w, RideId ride, PageState& state, WidgetIndex widget, int32_t selected, WidgetIndex first);

    // What the page shows, as text lines, for the showcase tour (M24c): one per tank row, then the stock lines and the
    // footer.
    [[nodiscard]] std::vector<std::string> PageText(RideId ride, const PageState& state);
} // namespace OpenRCT2::Ui::Windows::ZooTanks
