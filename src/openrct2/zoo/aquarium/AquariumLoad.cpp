/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumLoad.h"

#include "../../GameState.h"
#include "../../Diagnostic.h"
#include "../../Limits.h"
#include "../park/ZooParkChunk.h"
#include "AquariumRide.h"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace OpenRCT2::Zoo
{
    namespace
    {
        [[noreturn]] void Refuse(const char* what)
        {
            throw std::runtime_error(std::string("Park file has corrupt zoo data: ") + what);
        }

        template<typename T, typename Key>
        bool IsStrictlyIncreasing(const std::vector<T>& list, Key key)
        {
            return std::ranges::adjacent_find(list, [&key](const T& a, const T& b) { return !(key(a) < key(b)); })
                == list.end();
        }


        void ValidateTank(const AquariumTank& tank, uint32_t schemaVersion)
        {
            // Builds before schema 13 knew the four tank kinds only; a larger value there is not a display, it is damage.
            const auto kindCount = schemaVersion >= kZooSchemaHouses ? kDisplayKindCount : kTankKindCount;
            if (static_cast<uint8_t>(tank.kind) >= kindCount)
                Refuse("an aquarium tank is of an unknown kind");
            if (!IsStrictlyIncreasing(tank.stock, [](const TankStockRow& row) { return row.species; }))
                Refuse("an aquarium tank's stock is not sorted by species");
            if (std::ranges::any_of(tank.stock, [](const TankStockRow& row) { return row.count == 0; }))
                Refuse("an aquarium tank has an empty stock row");
        }
    } // namespace

    void ValidateAquariumState(const AquariumState& state, uint32_t schemaVersion)
    {
        if (state.aquariums.size() > Limits::kMaxRidesInPark)
            Refuse("more aquarium records than rides");
        if (!IsStrictlyIncreasing(state.aquariums, [](const AquariumRecord& record) { return record.ride; }))
            Refuse("aquarium records are not sorted by ride");
        for (const auto& record : state.aquariums)
        {
            if (record.tanks.size() > kMaxTanksPerAquarium)
                Refuse("an aquarium has more tanks than it can hold");
            for (const auto& tank : record.tanks)
                ValidateTank(tank, schemaVersion);
        }
    }

    AquariumState SanitiseAquariumState(AquariumState state, GameState_t& gameState, const TankSpeciesLookup& lookup)
    {
        std::erase_if(state.aquariums, [](const AquariumRecord& record) { return GetAquarium(record.ride) == nullptr; });
        for (auto& record : state.aquariums)
        {
            if (!IsServicingKeeper(gameState, record.serviceKeeper))
                record.serviceKeeper = EntityId::GetNull();
            const auto theme = HouseThemeOf(*GetAquarium(record.ride));
            // A display its house does not hold goes the way a removed display goes, with its stock: a park a mod or a
            // ride-object swap left like that loads without it rather than not at all (M26 review).
            const auto dropped = std::erase_if(record.tanks, [theme](const AquariumTank& tank) {
                return !ThemeAllows(theme, tank.kind);
            });
            if (dropped != 0)
                LOG_WARNING("Dropped %zu display(s) ride %u's house does not hold", dropped, static_cast<unsigned>(record.ride.ToUnderlying()));
            for (auto& tank : record.tanks)
            {
                std::erase_if(tank.stock, [&lookup](const TankStockRow& row) { return lookup(row.species) == nullptr; });
                if (TankLoad(tank, lookup) > GetTankSpec(tank.kind).capacity)
                    Refuse("an aquarium tank is stocked past its capacity");
            }
        }
        return state;
    }
} // namespace OpenRCT2::Zoo
