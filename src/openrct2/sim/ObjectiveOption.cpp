/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ObjectiveOption.h"

#include <algorithm>

namespace OpenRCT2::Sim
{
    int32_t GetObjectiveArg(const Scenario::Objective& objective, ObjectiveField field)
    {
        switch (field)
        {
            case ObjectiveField::numGuests:
                return objective.NumGuests;
            case ObjectiveField::year:
                return objective.Year;
            case ObjectiveField::moduleArg:
                return objective.moduleArg();
        }
        return 0;
    }

    bool ApplyObjectiveArg(Scenario::Objective& objective, const ObjectiveArgSpec& spec, int32_t steps)
    {
        const auto current = GetObjectiveArg(objective, spec.field);
        const auto wanted = static_cast<int64_t>(current) + static_cast<int64_t>(steps) * spec.step;
        const auto next = static_cast<int32_t>(std::clamp<int64_t>(wanted, spec.min, spec.max));
        if (next == current)
            return false;
        switch (spec.field)
        {
            case ObjectiveField::numGuests:
                objective.NumGuests = static_cast<uint16_t>(next);
                break;
            case ObjectiveField::year:
                objective.Year = static_cast<uint8_t>(next);
                break;
            case ObjectiveField::moduleArg:
                // Only bits 8-15 change; a module may keep more in the higher bits (the births kind's required
                // exhibit kind, D-3455), which an edit of the argument must not drop (D-3458).
                objective.Currency = (objective.Currency & ~static_cast<money64>(0xFF00))
                    | Scenario::Objective::packModuleCurrency(0, static_cast<uint8_t>(next));
                break;
        }
        return true;
    }

    const ModuleObjectiveOption* FindObjectiveOption(
        const std::vector<ModuleObjectiveOption>& options, const Scenario::Objective& objective)
    {
        if (objective.Type != Scenario::ObjectiveType::module)
            return nullptr;
        const auto it = std::find_if(options.begin(), options.end(), [&objective](const ModuleObjectiveOption& option) {
            return option.initial.Type == Scenario::ObjectiveType::module
                && option.initial.moduleKind() == objective.moduleKind();
        });
        return it == options.end() ? nullptr : &*it;
    }
} // namespace OpenRCT2::Sim
