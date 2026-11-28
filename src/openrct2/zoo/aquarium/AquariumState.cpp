/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumState.h"

#include <algorithm>
#include <iterator>

namespace OpenRCT2::Zoo
{
    namespace
    {
        auto LowerBound(std::vector<AquariumRecord>& records, RideId ride)
        {
            return std::ranges::lower_bound(records, ride, {}, &AquariumRecord::ride);
        }

        // The tank at `index` of the aquarium's record, null when either is missing.
        AquariumTank* FindTank(AquariumState& state, RideId ride, size_t index)
        {
            auto it = LowerBound(state.aquariums, ride);
            if (it == state.aquariums.end() || it->ride != ride || index >= it->tanks.size())
                return nullptr;
            return &it->tanks[index];
        }
    } // namespace

    const AquariumRecord* AquariumState::find(RideId ride) const
    {
        const auto it = std::ranges::lower_bound(aquariums, ride, {}, &AquariumRecord::ride);
        return it != aquariums.end() && it->ride == ride ? &*it : nullptr;
    }

    uint16_t CountOf(const AquariumTank& tank, ObjectEntryIndex species)
    {
        const auto it = std::ranges::find(tank.stock, species, &TankStockRow::species);
        return it == tank.stock.end() ? 0 : it->count;
    }

    uint32_t TankLoad(const AquariumTank& tank, const TankSpeciesLookup& lookup)
    {
        uint32_t load = 0;
        for (const auto& row : tank.stock)
        {
            const auto* traits = lookup ? lookup(row.species) : nullptr;
            load += static_cast<uint32_t>(traits == nullptr ? kMaxTankSpeciesSize : traits->size) * row.count;
        }
        return load;
    }

    uint32_t DistinctSpecies(const AquariumRecord& record)
    {
        std::vector<ObjectEntryIndex> seen;
        for (const auto& tank : record.tanks)
        {
            for (const auto& row : tank.stock)
                seen.push_back(row.species);
        }
        std::ranges::sort(seen);
        return static_cast<uint32_t>(std::distance(seen.begin(), std::unique(seen.begin(), seen.end())));
    }

    AquariumState WithTankAdded(AquariumState state, RideId ride, DisplayKind kind)
    {
        auto it = LowerBound(state.aquariums, ride);
        if (it == state.aquariums.end() || it->ride != ride)
            it = state.aquariums.insert(it, AquariumRecord{ .ride = ride });
        it->tanks.push_back(AquariumTank{ .kind = kind });
        return state;
    }

    AquariumState WithTankRemoved(AquariumState state, RideId ride, size_t index)
    {
        auto it = LowerBound(state.aquariums, ride);
        if (it != state.aquariums.end() && it->ride == ride && index < it->tanks.size())
            it->tanks.erase(it->tanks.begin() + static_cast<std::ptrdiff_t>(index));
        return state;
    }

    AquariumState WithStockChanged(AquariumState state, RideId ride, size_t index, ObjectEntryIndex species, int32_t delta)
    {
        auto* tank = FindTank(state, ride, index);
        if (tank == nullptr || delta == 0)
            return state;
        auto& stock = tank->stock;
        auto row = std::ranges::lower_bound(stock, species, {}, &TankStockRow::species);
        if (row == stock.end() || row->species != species)
            row = stock.insert(row, TankStockRow{ .species = species });
        const int32_t count = std::max<int32_t>(0, static_cast<int32_t>(row->count) + delta);
        if (count == 0)
            stock.erase(row);
        else
            row->count = static_cast<uint16_t>(std::min<int32_t>(count, UINT16_MAX));
        return state;
    }

    AquariumState WithRecord(AquariumState state, AquariumRecord record)
    {
        auto it = LowerBound(state.aquariums, record.ride);
        if (it != state.aquariums.end() && it->ride == record.ride)
            *it = std::move(record);
        else
            state.aquariums.insert(it, std::move(record));
        return state;
    }

    AquariumState WithoutAquarium(AquariumState state, RideId ride)
    {
        std::erase_if(state.aquariums, [ride](const AquariumRecord& record) { return record.ride == ride; });
        return state;
    }
} // namespace OpenRCT2::Zoo
