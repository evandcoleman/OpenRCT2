/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../Identifiers.h"
#include "../../core/Money.hpp"
#include "../../object/ObjectTypes.h"
#include "AquariumRules.h"
#include "TankKind.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace OpenRCT2::Zoo
{
    // How many of one species a tank holds. A tank's rows are sorted by species with no zero counts.
    struct TankStockRow
    {
        ObjectEntryIndex species{ kObjectEntryIndexNull };
        uint16_t count{};

        bool operator==(const TankStockRow&) const = default;
    };

    // One tank in an aquarium (D-3404): its kind, its condition (D-3407) and what lives in it.
    struct AquariumTank
    {
        DisplayKind kind{ DisplayKind::reef };
        uint8_t water{ kTankFull };
        uint8_t food{ kTankFull };
        // Only the octopus den uses it (D-3408); the others keep it full.
        uint8_t denSecurity{ kTankFull };
        std::vector<TankStockRow> stock;

        bool operator==(const AquariumTank&) const = default;
    };

    // What one aquarium has seen over the whole game.
    struct AquariumTotals
    {
        uint32_t visits{};
        money64 donations{};
        uint32_t escapes{};

        bool operator==(const AquariumTotals&) const = default;
    };

    // The tanks of one aquarium building (a ride of type aquarium, D-3402), in the order they were added.
    struct AquariumRecord
    {
        RideId ride{ RideId::GetNull() };
        // The keeper servicing the tanks (D-3409), null when none.
        EntityId serviceKeeper{ EntityId::GetNull() };
        // The tick the keeper's current tank started (it takes kServiceTicksPerTank); meaningless with no keeper.
        uint32_t serviceTick{};
        std::vector<AquariumTank> tanks;
        AquariumTotals totals;

        bool operator==(const AquariumRecord&) const = default;
    };

    /**
     * Every aquarium's tanks (M24, D-3417), sorted by ride id. An aquarium with no record has no tanks yet. Out of the
     * desync snapshot, like the rest of the zoo state (D-2706). The With* functions return a changed copy.
     */
    struct AquariumState
    {
        std::vector<AquariumRecord> aquariums;

        // Null when the aquarium has no record.
        [[nodiscard]] const AquariumRecord* find(RideId ride) const;

        bool operator==(const AquariumState&) const = default;
    };

    // A tank species' traits by object index; null for anything that is not a loaded tank species.
    using TankSpeciesLookup = std::function<const DisplaySpeciesTraits*(ObjectEntryIndex)>;

    // How many of `species` the tank holds.
    [[nodiscard]] uint16_t CountOf(const AquariumTank& tank, ObjectEntryIndex species);
    // Σ size × count over the tank's stock (D-3406). Rows of unknown species count as the largest size, so a tank can
    // never look emptier than it is.
    [[nodiscard]] uint32_t TankLoad(const AquariumTank& tank, const TankSpeciesLookup& lookup);
    // Distinct species stocked over the aquarium's tanks.
    [[nodiscard]] uint32_t DistinctSpecies(const AquariumRecord& record);

    // A new tank of `kind`, full of water and food, at the end of the aquarium's list; the record is made when missing.
    [[nodiscard]] AquariumState WithTankAdded(AquariumState state, RideId ride, DisplayKind kind);
    // The tank at `index` gone with its stock. The record stays, with its totals, even with no tanks left.
    [[nodiscard]] AquariumState WithTankRemoved(AquariumState state, RideId ride, size_t index);
    // `delta` more (or fewer) of `species` in the tank at `index`; a row reaching 0 is dropped. The caller checks the
    // change is allowed: a negative delta never takes a row below 0.
    [[nodiscard]] AquariumState WithStockChanged(
        AquariumState state, RideId ride, size_t index, ObjectEntryIndex species, int32_t delta);
    // `record` in place of the record for its ride (added when missing).
    [[nodiscard]] AquariumState WithRecord(AquariumState state, AquariumRecord record);
    // The aquarium's record gone, as when the building is demolished.
    [[nodiscard]] AquariumState WithoutAquarium(AquariumState state, RideId ride);
} // namespace OpenRCT2::Zoo
