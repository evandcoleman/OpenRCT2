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
     * Aquarium tanks (M24, D-3404, D-3406). A tank is data on an aquarium building; its kind fixes its price,
     * capacity, water temperature and how fast its water fouls. The values are saved as bytes, so append only.
     */
    enum class TankKind : uint8_t
    {
        reef,
        jellyfish,
        sharkTunnel,
        octopusDen,
        count,
    };
    constexpr uint8_t kTankKindCount = static_cast<uint8_t>(TankKind::count);

    // Water temperature bands. A tank kind has exactly one; a species accepts a set of them (a bit per band).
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

    // A set of tank kinds, a bit per kind.
    using TankKindSet = uint8_t;
    constexpr TankKindSet TankKindBit(TankKind kind)
    {
        return static_cast<TankKindSet>(1u << static_cast<uint8_t>(kind));
    }

    struct TankSpec
    {
        money64 cost{};          // to build the tank
        uint16_t capacity{};     // load units (species size x count)
        WaterTemperature temperature{};
        uint8_t baseWaterDecay{}; // water quality lost a day with an empty tank
        bool loadFoulsWater{};    // the stock's load adds up to 16 more a day (all but the den, D-3404)
        money64 serviceCost{};    // a keeper's visit, charged to animal feed
    };

    // The D-3404 table. `kind` must be below TankKind::count.
    [[nodiscard]] const TankSpec& GetTankSpec(TankKind kind);

    // Stable lowercase names ("reef", "jellyfish", "shark_tunnel", "octopus_den") for objects and stats.
    [[nodiscard]] std::string_view TankKindName(TankKind kind);
    [[nodiscard]] std::optional<TankKind> TankKindFromName(std::string_view name);
    [[nodiscard]] std::string_view WaterTemperatureName(WaterTemperature t);
    [[nodiscard]] std::optional<WaterTemperature> WaterTemperatureFromName(std::string_view name);
} // namespace OpenRCT2::Zoo
