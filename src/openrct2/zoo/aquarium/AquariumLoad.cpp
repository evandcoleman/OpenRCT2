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
#include "../../Limits.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Staff.h"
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

        bool IsZookeeper(GameState_t& gameState, EntityId id)
        {
            const auto* staff = gameState.entities.getEntity<Staff>(id);
            return staff != nullptr && staff->assignedStaffType == StaffType::zookeeper;
        }

        void ValidateTank(const AquariumTank& tank)
        {
            if (tank.kind >= TankKind::count)
                Refuse("an aquarium tank is of an unknown kind");
            if (!IsStrictlyIncreasing(tank.stock, [](const TankStockRow& row) { return row.species; }))
                Refuse("an aquarium tank's stock is not sorted by species");
            if (std::ranges::any_of(tank.stock, [](const TankStockRow& row) { return row.count == 0; }))
                Refuse("an aquarium tank has an empty stock row");
        }
    } // namespace

    void ValidateAquariumState(const AquariumState& state)
    {
        if (state.aquariums.size() > Limits::kMaxRidesInPark)
            Refuse("more aquarium records than rides");
        if (!IsStrictlyIncreasing(state.aquariums, [](const AquariumRecord& record) { return record.ride; }))
            Refuse("aquarium records are not sorted by ride");
        for (const auto& record : state.aquariums)
        {
            if (record.tanks.size() > kMaxTanksPerAquarium)
                Refuse("an aquarium has more tanks than it can hold");
            std::ranges::for_each(record.tanks, ValidateTank);
        }
    }

    AquariumState SanitiseAquariumState(AquariumState state, GameState_t& gameState, const TankSpeciesLookup& lookup)
    {
        std::erase_if(state.aquariums, [](const AquariumRecord& record) { return GetAquarium(record.ride) == nullptr; });
        for (auto& record : state.aquariums)
        {
            if (!IsZookeeper(gameState, record.serviceKeeper))
                record.serviceKeeper = EntityId::GetNull();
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
