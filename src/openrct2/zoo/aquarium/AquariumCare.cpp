/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumCare.h"

#include "../../GameState.h"
#include "../../localisation/Formatter.h"
#include "../../localisation/StringIds.h"
#include "../../management/NewsItem.h"
#include "../../ride/Ride.h"
#include "../ZooState.h"
#include "../welfare/Welfare.h"
#include "AquariumRide.h"
#include "AquariumRules.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Whether a tank of `kind` suits the species: its kind and its water temperature (D-3406).
        bool Fits(DisplayKind kind, const DisplaySpeciesTraits& traits)
        {
            return (traits.kinds & DisplayKindBit(kind)) != 0
                && (traits.temperature & TemperatureBit(GetTankSpec(kind).temperature)) != 0;
        }

        // One day of decay for a tank with this load (D-3407): water and food by the load, a den's security by its rate.
        AquariumTank Decay(AquariumTank tank, uint32_t load)
        {
            tank.water = Decayed(tank.water, DailyWaterDecay(tank.kind, load));
            tank.food = Decayed(tank.food, DailyFoodDecay(load));
            if (tank.kind == DisplayKind::octopusDen)
                tank.denSecurity = Decayed(tank.denSecurity, kDenSecurityDecayPerDay);
            return tank;
        }

        // The species that breaks out of this tank today, or kObjectEntryIndexNull (D-3408): the lowest-indexed escape
        // artist stocked, once the den's security is gone.
        ObjectEntryIndex Escapee(const AquariumTank& tank, const TankSpeciesLookup& lookup)
        {
            const auto artist = std::ranges::find_if(tank.stock, [&lookup](const TankStockRow& row) {
                const auto* traits = lookup(row.species);
                return traits != nullptr && traits->escapeArtist;
            });
            const bool stocked = artist != tank.stock.end();
            return OctopusEscapes(tank.denSecurity, stocked) ? artist->species : kObjectEntryIndexNull;
        }

        // The tank with one fewer of `species` (it holds at least one); an emptied row goes.
        AquariumTank WithoutOne(AquariumTank tank, ObjectEntryIndex species)
        {
            const auto row = std::ranges::find(tank.stock, species, &TankStockRow::species);
            if (row->count <= 1)
                tank.stock.erase(row);
            else
                row->count--;
            return tank;
        }

        void AnnounceEscape(GameState_t& gameState, const AquariumEscape& escape, const SpeciesLookup& species)
        {
            const auto* object = species ? species(escape.species) : nullptr;
            const auto* ride = GetAquarium(escape.ride);
            if (object == nullptr || object->getNameStringId() == kStringIdNone || ride == nullptr)
                return;
            Formatter ft;
            ft.Add<StringId>(object->getNameStringId());
            ride->formatNameTo(ft);
            gameState.park.newsItems.addItemToQueue(
                News::ItemType::ride, STR_ZOO_NEWS_TANK_ESCAPE, escape.ride.ToUnderlying(), ft);
        }
    } // namespace

    AquariumDayResult AdvanceAquariumDay(AquariumState state, const TankSpeciesLookup& lookup)
    {
        AquariumDayResult result;
        for (auto& record : state.aquariums)
        {
            for (auto& slot : record.tanks)
            {
                auto tank = Decay(slot, TankLoad(slot, lookup));
                const auto escapee = Escapee(tank, lookup);
                if (escapee != kObjectEntryIndexNull)
                {
                    tank = WithoutOne(std::move(tank), escapee);
                    record.totals.escapes++;
                    result.escapes.push_back({ record.ride, escapee });
                }
                slot = std::move(tank);
            }
        }
        result.state = std::move(state);
        return result;
    }

    std::optional<uint8_t> TankWelfare(const AquariumTank& tank, const TankSpeciesLookup& lookup)
    {
        if (tank.stock.empty())
            return std::nullopt;
        uint32_t total = 0;
        for (const auto& row : tank.stock)
            total += RowWelfare(tank, row, lookup);
        return static_cast<uint8_t>(total / tank.stock.size());
    }

    uint8_t RowWelfare(const AquariumTank& tank, const TankStockRow& row, const TankSpeciesLookup& lookup)
    {
        const auto* traits = lookup ? lookup(row.species) : nullptr;
        const bool fits = traits != nullptr && Fits(tank.kind, *traits);
        const uint8_t groupMin = traits == nullptr ? 1 : traits->groupMin;
        return ComputeWelfare(TankNeeds(TankCondition{ tank.water, tank.food }, fits, row.count, groupMin)).welfare;
    }

    bool NeedsService(const AquariumTank& tank)
    {
        return tank.water < kServiceWaterBelow || tank.food < kServiceFoodBelow || tank.denSecurity < kServiceDenBelow;
    }

    bool AnyTankNeedsService(const AquariumRecord& record)
    {
        return std::ranges::any_of(record.tanks, NeedsService);
    }

    AquariumTank Serviced(AquariumTank tank)
    {
        tank.water = kTankFull;
        tank.food = kTankFull;
        tank.denSecurity = kTankFull;
        return tank;
    }

    void RunAquariumDay(GameState_t& gameState, const SpeciesLookup& species)
    {
        auto& zoo = GetZooState(gameState);
        if (zoo.aquariums.aquariums.empty())
            return;
        auto day = AdvanceAquariumDay(std::move(zoo.aquariums), TankSpeciesFrom(species));
        zoo.aquariums = std::move(day.state);
        for (const auto& escape : day.escapes)
        {
            zoo.careTotals.escapeesRemoved++;
            AnnounceEscape(gameState, escape, species);
        }
    }
} // namespace OpenRCT2::Zoo
