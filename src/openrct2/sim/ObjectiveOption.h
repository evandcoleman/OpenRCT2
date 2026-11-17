/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../localisation/StringIdType.h"
#include "../scenario/ScenarioObjective.h"

#include <cstdint>
#include <vector>

/**
 * Module objectives in the scenario editor (D-1809). A module describes each objective kind it owns as an option:
 * its dropdown name, the objective it starts from, and up to three adjustable arguments, each a field of the
 * Objective with a range and a step. The editor window only reads these; nothing here names a module.
 */
namespace OpenRCT2::Sim
{
    // Which Objective field an argument edits.
    enum class ObjectiveField : uint8_t
    {
        numGuests, // the target count (NumGuests)
        year,      // the deadline year (Year)
        moduleArg, // the module's 8-bit argument, packed in Currency (D-1706)
    };

    // How the editor shows an argument's value.
    enum class ObjectiveArgDisplay : uint8_t
    {
        count,
        date,           // a deadline year, shown as the end of that year's October
        percentOfUnit8, // 0-255 shown as 0-100%
    };

    struct ObjectiveArgSpec
    {
        StringId label{};
        ObjectiveField field{};
        ObjectiveArgDisplay display{};
        int32_t min{};
        int32_t max{};
        int32_t step{ 1 };
    };

    struct ModuleObjectiveOption
    {
        StringId name{};
        Scenario::Objective initial{};
        std::vector<ObjectiveArgSpec> args;
    };

    [[nodiscard]] int32_t GetObjectiveArg(const Scenario::Objective& objective, ObjectiveField field);
    /**
     * Moves an argument `steps` steps (negative to reduce), clamped to the spec's range. False, and the objective
     * unchanged, when it is already at the bound in that direction (the window then says it can't go further).
     */
    bool ApplyObjectiveArg(Scenario::Objective& objective, const ObjectiveArgSpec& spec, int32_t steps);
    // The option whose kind a module objective has; null for any other objective.
    [[nodiscard]] const ModuleObjectiveOption* FindObjectiveOption(
        const std::vector<ModuleObjectiveOption>& options, const Scenario::Objective& objective);
} // namespace OpenRCT2::Sim
