/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Money.hpp"
#include "../../localisation/StringIdType.h"
#include "AquariumState.h"
#include "HouseTheme.h"

#include <array>
#include <cstdint>
#include <optional>
#include <limits>
#include <span>
#include <vector>

namespace OpenRCT2::Zoo
{
    /**
     * What the aquarium's Tanks page shows (M24b, D-3418), built from the saved record and the loaded tank species with
     * no game context: one row per tank, the stock controls of each tank, the add-tank menu and the footer. The window
     * only lays it out and fires the actions; every enable rule and every refusal reason comes from here.
     */

    // A loaded tank species as the page sees it.
    struct TankSpeciesEntry
    {
        ObjectEntryIndex index{ kObjectEntryIndexNull };
        DisplaySpeciesTraits traits;
        bool invented{};
        money64 price{};
    };

    // One species' line under a tank: its count, and whether one more can go in or one can come out. A species that
    // can't go in carries the reason the stock action would give (D-3405, D-3406).
    struct StockLineView
    {
        ObjectEntryIndex species{ kObjectEntryIndexNull };
        uint16_t count{};
        money64 price{};
        bool canAdd{};
        StringId addRefusal{ kStringIdNone };
        bool canRemove{};
    };

    // A condition bar: its level out of kTankFull, and whether it is low enough to call a keeper (D-3409).
    struct TankBarView
    {
        uint8_t level{};
        bool low{};
    };

    struct TankRowView
    {
        DisplayKind kind{};
        StringId name{ kStringIdNone };
        StringId temperature{ kStringIdNone };
        uint32_t load{};
        uint16_t capacity{};
        TankBarView water;
        TankBarView food;
        // The octopus den's security; every other kind has none (D-3408).
        std::optional<TankBarView> den;
        // Over the tank's animals (D-3407); none for an empty tank.
        std::optional<uint8_t> welfare;
        // What lives in the tank, as the icons with counts the row draws.
        std::vector<TankStockRow> stock;
        // Every loaded tank species, in the order given, so a wrong tank shows why it is wrong.
        // The species lines of the page `page` shows, at most `maxLines` of them.
        std::vector<StockLineView> lines;
        // M27: every species the row could list, the page `lines` is (past the last page: the last), and how many pages
        // there are (at least 1), so a kind with more species than the page has lines is still fully reachable.
        size_t totalLines{};
        size_t page{};
        size_t pageCount{ 1 };
    };

    struct AddTankOptionView
    {
        DisplayKind kind{};
        StringId name{ kStringIdNone };
        money64 cost{};
        bool affordable{};
    };

    // What the park makes of the building at the door (D-3413).
    struct AquariumMoneyInput
    {
        bool parkHasMoney{ true };
        money64 cash{};
        money64 ticketPrice{};
    };

    enum class AquariumFooter : uint8_t
    {
        noMoney,   // a park without money: nothing to show
        ticket,    // a paid ticket
        donations, // free entry; guests donate
    };

    struct AquariumFooterView
    {
        AquariumFooter kind{ AquariumFooter::noMoney };
        money64 ticketPrice{};
        money64 donations{};
        uint32_t visits{};
    };

    struct AquariumView
    {
        std::vector<TankRowView> rows;
        bool canAddTank{};
        StringId addRefusal{ kStringIdNone };
        // One per display kind the house may hold, in the theme's order (M26, D-3732).
        std::vector<AddTankOptionView> addOptions;
        AquariumFooterView footer;
    };

    // The page for an aquarium with `record` (null when it has no tanks yet). `kinds` are the display kinds the house
    // may add, the aquarium's tanks by default. `species` is every species the house could hold: a tank's load and welfare
    // read their sizes from all of it, whatever `maxLines` leaves on the page. Each row lists at most `maxLines` of them,
    // the ones that fit its tank's kind first (M26: a fifth species must not drop out of the page's maths). M27: the rest are
    // on later pages; `page` picks one (past the last: the last). D-3768: with the house's `theme`, a row lists the species
    // of that theme that fit its kind first, then the other species that fit, then those that don't (each group in the
    // order given).
    [[nodiscard]] AquariumView BuildAquariumView(
        const AquariumRecord* record, std::span<const TankSpeciesEntry> species, const AquariumMoneyInput& money,
        std::span<const DisplayKind> kinds = DisplayKindsOf(HouseTheme::aquarium),
        size_t maxLines = std::numeric_limits<size_t>::max(), size_t page = 0,
        std::optional<HouseTheme> theme = std::nullopt);

    // The name of a tank kind ("Reef tank") and of a water temperature band ("Tropical").
    [[nodiscard]] StringId TankKindNameString(DisplayKind kind);
    [[nodiscard]] StringId WaterTemperatureString(WaterTemperature temperature);
} // namespace OpenRCT2::Zoo
