/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "TankKind.h"

#include <array>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // D-3404, money in tenths of a pound.
        constexpr std::array<TankSpec, kTankKindCount> kTankSpecs = { {
            { .cost = 20000, .capacity = 24, .temperature = WaterTemperature::tropical, .baseWaterDecay = 8, .loadFoulsWater = true, .serviceCost = 200 },
            { .cost = 25000, .capacity = 24, .temperature = WaterTemperature::temperate, .baseWaterDecay = 6, .loadFoulsWater = true, .serviceCost = 100 },
            { .cost = 120000, .capacity = 40, .temperature = WaterTemperature::tropical, .baseWaterDecay = 10, .loadFoulsWater = true, .serviceCost = 600 },
            { .cost = 30000, .capacity = 4, .temperature = WaterTemperature::cold, .baseWaterDecay = 6, .loadFoulsWater = false, .serviceCost = 150 },
        } };

        constexpr std::array<std::string_view, kTankKindCount> kTankKindNames = { "reef", "jellyfish", "shark_tunnel",
                                                                                   "octopus_den" };
        constexpr std::array<std::string_view, static_cast<size_t>(WaterTemperature::count)> kTemperatureNames = {
            "tropical", "temperate", "cold"
        };
    } // namespace

    const TankSpec& GetTankSpec(TankKind kind)
    {
        return kTankSpecs[static_cast<size_t>(kind) % kTankSpecs.size()];
    }

    std::string_view TankKindName(TankKind kind)
    {
        const auto i = static_cast<size_t>(kind);
        return i < kTankKindNames.size() ? kTankKindNames[i] : std::string_view{};
    }

    std::optional<TankKind> TankKindFromName(std::string_view name)
    {
        for (size_t i = 0; i < kTankKindNames.size(); i++)
        {
            if (kTankKindNames[i] == name)
                return static_cast<TankKind>(i);
        }
        return std::nullopt;
    }

    std::string_view WaterTemperatureName(WaterTemperature t)
    {
        const auto i = static_cast<size_t>(t);
        return i < kTemperatureNames.size() ? kTemperatureNames[i] : std::string_view{};
    }

    std::optional<WaterTemperature> WaterTemperatureFromName(std::string_view name)
    {
        for (size_t i = 0; i < kTemperatureNames.size(); i++)
        {
            if (kTemperatureNames[i] == name)
                return static_cast<WaterTemperature>(i);
        }
        return std::nullopt;
    }
} // namespace OpenRCT2::Zoo
