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

#include <cstdint>
#include <optional>
#include <string_view>

namespace OpenRCT2::Zoo
{
    /**
     * Exhibit house displays (M24 tanks, generalised in M26, D-3404, D-3732). A display is data on a house building;
     * its kind fixes its price, capacity, temperature and how fast it fouls. The values are saved as bytes, so append
     * only. 0..3 are the aquarium's tanks and never move; the others belong to the other house themes.
     */
    enum class DisplayKind : uint8_t
    {
        reef,
        jellyfish,
        sharkTunnel,
        octopusDen,
        terrarium,
        habitatCase,
        nocturnalCase,
        aviaryRoom,
        count,
    };
    constexpr uint8_t kDisplayKindCount = static_cast<uint8_t>(DisplayKind::count);
    // The kinds below this are the aquarium's tanks: what schema 12 and older saves may hold (D-3734).
    constexpr uint8_t kTankKindCount = static_cast<uint8_t>(DisplayKind::terrarium);

    // Temperature bands (water for the tanks, air for the other displays). A display kind has exactly one; a species
    // accepts a set of them (a bit per band).
    enum class WaterTemperature : uint8_t
    {
        tropical,
        temperate,
        cold,
        count,
    };
    using TemperatureBands = uint8_t;
    constexpr TemperatureBands TemperatureBit(WaterTemperature t)
    {
        return static_cast<TemperatureBands>(1u << static_cast<uint8_t>(t));
    }

    // A set of display kinds, a bit per kind.
    using DisplayKindSet = uint8_t;
    constexpr DisplayKindSet DisplayKindBit(DisplayKind kind)
    {
        return static_cast<DisplayKindSet>(1u << static_cast<uint8_t>(kind));
    }

    struct TankSpec
    {
        money64 cost{};          // to build the display
        uint16_t capacity{};     // load units (species size x count)
        WaterTemperature temperature{};
        uint8_t baseWaterDecay{}; // water quality lost a day with an empty tank
        bool loadFoulsWater{};    // the stock's load adds up to 16 more a day (all but the den, D-3404)
        money64 serviceCost{};    // a keeper's visit, charged to animal feed
    };

    // The D-3404 table, with the other kinds' rows (D-3733). `kind` must be below DisplayKind::count.
    [[nodiscard]] const TankSpec& GetTankSpec(DisplayKind kind);

    // Stable lowercase names ("reef", "jellyfish", "shark_tunnel", "octopus_den", "terrarium", "habitat_case",
    // "nocturnal_case", "aviary_room") for objects and stats.
    [[nodiscard]] std::string_view DisplayKindName(DisplayKind kind);
    [[nodiscard]] std::optional<DisplayKind> DisplayKindFromName(std::string_view name);
    [[nodiscard]] std::string_view WaterTemperatureName(WaterTemperature t);
    [[nodiscard]] std::optional<WaterTemperature> WaterTemperatureFromName(std::string_view name);
} // namespace OpenRCT2::Zoo
