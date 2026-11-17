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
#include "ScriptedParkBuilder.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace OpenRCT2::Zoo
{
    // Knobs a scripted scenario exposes to `zoo-sim --set`.
    struct ScenarioOptions
    {
        uint32_t animals{};
        uint32_t keepers{};
        money64 entranceFee{};
    };

    using ScenarioBuildFunc = ScriptedParkResult (*)(GameState_t&, IContext&, const ScenarioOptions&);

    struct ScriptedScenario
    {
        std::string_view name;
        std::string_view description;
        ScenarioOptions defaults;
        ScenarioBuildFunc build;
    };

    // Every named scenario, in listing order.
    std::span<const ScriptedScenario> ScriptedScenarios();
    // nullptr for an unknown name.
    const ScriptedScenario* FindScriptedScenario(std::string_view name);
} // namespace OpenRCT2::Zoo
