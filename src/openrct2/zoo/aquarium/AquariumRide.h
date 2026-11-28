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
#include "../../localisation/StringIdType.h"
#include "../object/AnimalObject.h"
#include "AquariumRules.h"
#include "AquariumState.h"
#include "HouseResearch.h"
#include "HouseTheme.h"

#include "../../world/Location.hpp"

#include <array>
#include <optional>
#include <string_view>
#include <vector>

struct RideObjectEntry;

namespace OpenRCT2
{
    struct GameState_t;
    struct Ride;
}

namespace OpenRCT2::Zoo
{
    // The aquarium's ride object and its tank species, in the order a park researches them (D-3415).
    constexpr std::string_view kAquariumRideObject = "zoo.ride.aquarium";
    constexpr std::array<std::string_view, 4> kTankSpeciesResearchOrder{
        "zoo.animal.clownfish",
        "zoo.animal.moon_jelly",
        "zoo.animal.giant_pacific_octopus",
        "zoo.animal.blacktip_reef_shark",
    };

    // The theme of a house (M26, D-3731): what its ride object's `zooHouse` block names; the aquarium for an object
    // without one.
    [[nodiscard]] HouseTheme HouseThemeOf(const Ride& ride);
    // The display kinds the house holds, in the theme's order (the order of its object's last icons).
    [[nodiscard]] std::vector<DisplayKind> HouseDisplayKinds(const Ride& ride);
    // Where `kind` sits in HouseDisplayKinds: the slot of its icon among the object's last images (D-3732 order, not the
    // DisplayKind enum's). Empty for a kind the house does not hold.
    [[nodiscard]] std::optional<size_t> HouseDisplayKindPosition(const Ride& ride, DisplayKind kind);

    // Whether a house built from `entry` (an aquarium-type ride object) holds every display of `record` (null: none):
    // each display's kind is one the object's theme allows and its `zooHouse` display set names (M26 review).
    [[nodiscard]] bool HouseObjectCoversDisplays(const RideObjectEntry& entry, const AquariumRecord* record);

    // The aquarium with this id (M24, D-3402); null when no ride has the id or the ride is of another type.
    [[nodiscard]] Ride* GetAquarium(RideId ride);
    // Tank species traits from the animal objects `species` finds; null for a land species or an unloaded index.
    [[nodiscard]] TankSpeciesLookup TankSpeciesFrom(SpeciesLookup species);
    // Where a keeper goes in to service the tanks (D-3409): the path tile before the entrance, and the edge of that tile
    // the entrance is on.
    struct ServiceDoor
    {
        TileCoordsXYZ pathTile;
        Direction edge{};
    };
    // Null when the aquarium has no entrance.
    [[nodiscard]] std::optional<ServiceDoor> AquariumServiceDoor(const Ride& ride);
    // Whether `keeper` is a living zookeeper inside an aquarium servicing it (PeepState::servicingTanks).
    [[nodiscard]] bool IsServicingKeeper(GameState_t& gameState, EntityId keeper);

    // The message a stocking refusal shows (kStringIdNone for none).
    [[nodiscard]] StringId StockRefusalMessage(StockRefusal refusal);
} // namespace OpenRCT2::Zoo
