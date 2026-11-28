/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumRide.h"

#include "../../GameState.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Staff.h"
#include "../../localisation/StringIds.h"
#include "../../ride/Ride.h"
#include "../../ride/RideEntry.h"
#include "../../world/Map.h"

#include <algorithm>
#include <utility>

namespace OpenRCT2::Zoo
{
    namespace
    {
        HouseTheme ThemeOfEntry(const RideObjectEntry* entry)
        {
            if (entry == nullptr || entry->zooHouseTheme >= kHouseThemeCount)
                return HouseTheme::aquarium;
            return static_cast<HouseTheme>(entry->zooHouseTheme);
        }

        // An object with no block holds all of its theme's kinds (the aquarium's four).
        DisplayKindSet HeldKinds(const RideObjectEntry* entry)
        {
            const auto theme = ThemeOfEntry(entry);
            return entry == nullptr || entry->zooDisplayKinds == 0
                ? AllowedDisplayKinds(theme)
                : static_cast<DisplayKindSet>(entry->zooDisplayKinds & AllowedDisplayKinds(theme));
        }
    } // namespace

    HouseTheme HouseThemeOf(const Ride& ride)
    {
        return ThemeOfEntry(ride.getRideEntry());
    }

    bool HouseObjectCoversDisplays(const RideObjectEntry& entry, const AquariumRecord* record)
    {
        if (record == nullptr)
            return true;
        const auto held = HeldKinds(&entry);
        return std::ranges::all_of(record->tanks, [held](const AquariumTank& tank) {
            return tank.kind < DisplayKind::count && (held & DisplayKindBit(tank.kind)) != 0;
        });
    }

    std::vector<DisplayKind> HouseDisplayKinds(const Ride& ride)
    {
        const auto theme = HouseThemeOf(ride);
        const DisplayKindSet held = HeldKinds(ride.getRideEntry());
        std::vector<DisplayKind> kinds;
        for (const auto kind : DisplayKindsOf(theme))
        {
            if ((held & DisplayKindBit(kind)) != 0)
                kinds.push_back(kind);
        }
        return kinds;
    }

    std::optional<size_t> HouseDisplayKindPosition(const Ride& ride, DisplayKind kind)
    {
        const auto kinds = HouseDisplayKinds(ride);
        const auto at = std::ranges::find(kinds, kind);
        if (at == kinds.end())
            return std::nullopt;
        return static_cast<size_t>(at - kinds.begin());
    }

    Ride* GetAquarium(RideId ride)
    {
        auto* found = GetRide(ride);
        return found != nullptr && found->type == RIDE_TYPE_AQUARIUM ? found : nullptr;
    }

    std::optional<ServiceDoor> AquariumServiceDoor(const Ride& ride)
    {
        const auto& entrance = ride.getStation().entrance;
        if (entrance.isNull())
            return std::nullopt;
        // The entrance faces its station; the path it opens onto is on the other side.
        const auto edge = static_cast<Direction>(entrance.direction & 3);
        const auto& toStation = CoordsDirectionDelta[edge];
        const TileCoordsXYZ path{ entrance.x - toStation.x / kCoordsXYStep, entrance.y - toStation.y / kCoordsXYStep, entrance.z };
        return ServiceDoor{ path, edge };
    }

    bool IsServicingKeeper(GameState_t& gameState, EntityId keeper)
    {
        const auto* staff = gameState.entities.getEntity<Staff>(keeper);
        return staff != nullptr && staff->assignedStaffType == StaffType::zookeeper
            && staff->state == PeepState::servicingTanks;
    }

    TankSpeciesLookup TankSpeciesFrom(SpeciesLookup species)
    {
        return [species = std::move(species)](ObjectEntryIndex index) -> const DisplaySpeciesTraits* {
            const auto* object = species ? species(index) : nullptr;
            if (object == nullptr || !object->getSpecies().display.has_value())
                return nullptr;
            return &*object->getSpecies().display;
        };
    }

    StringId StockRefusalMessage(StockRefusal refusal)
    {
        switch (refusal)
        {
            case StockRefusal::none:
                return kStringIdNone;
            case StockRefusal::wrongKind:
                return STR_ZOO_WRONG_TANK_KIND;
            case StockRefusal::wrongTemperature:
                return STR_ZOO_WRONG_WATER_TEMPERATURE;
            case StockRefusal::tankFull:
                return STR_ZOO_TANK_FULL;
            case StockRefusal::tooManyOfSpecies:
                return STR_ZOO_TOO_MANY_OF_SPECIES;
        }
        return kStringIdNone;
    }
} // namespace OpenRCT2::Zoo
