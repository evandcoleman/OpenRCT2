/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "StaffTypeRegistry.h"

#include "../GameState.h"

#include <stdexcept>

namespace OpenRCT2
{
    namespace
    {
        // The upstream staff types. Each hook does what its `switch (assignedStaffType)` case did.
        constexpr StaffTypeDescriptor kHandyman{
            .type = StaffType::handyman,
            .scriptName = "handyman",
            .animationPeepType = AnimationPeepType::handyman,
            .animationObjectName = "handyman",
            .wage = 50.00_GBP,
            .doPathFinding = [](Staff& staff) { return staff.doHandymanPathFinding(); },
            .colour = [](const GameState_t& gameState) { return gameState.park.staffHandymanColour; },
        };
        constexpr StaffTypeDescriptor kMechanic{
            .type = StaffType::mechanic,
            .scriptName = "mechanic",
            .animationPeepType = AnimationPeepType::mechanic,
            .animationObjectName = "mechanic",
            .wage = 80.00_GBP,
            .doPathFinding = [](Staff& staff) { return staff.doMechanicPathFinding(); },
            .colour = [](const GameState_t& gameState) { return gameState.park.staffMechanicColour; },
        };
        constexpr StaffTypeDescriptor kSecurity{
            .type = StaffType::security,
            .scriptName = "security",
            .animationPeepType = AnimationPeepType::security,
            .animationObjectName = "security",
            .wage = 60.00_GBP,
            .doPathFinding = [](Staff& staff) { return staff.doMiscPathFinding(); },
            .colour = [](const GameState_t& gameState) { return gameState.park.staffSecurityColour; },
        };
        constexpr StaffTypeDescriptor kEntertainer{
            .type = StaffType::entertainer,
            .scriptName = "entertainer",
            .animationPeepType = AnimationPeepType::entertainer,
            .animationObjectName = "entertainer",
            .wage = 55.00_GBP,
            .doPathFinding = [](Staff& staff) { return staff.doEntertainerPathFinding(); },
            .colour = [](const GameState_t&) { return Drawing::Colour::black; },
        };

        template<typename TPred>
        const StaffTypeDescriptor* FindIf(const std::vector<const StaffTypeDescriptor*>& all, TPred&& pred)
        {
            for (const auto* descriptor : all)
            {
                if (pred(*descriptor))
                    return descriptor;
            }
            return nullptr;
        }
    } // namespace

    void StaffTypeRegistry::add(const StaffTypeDescriptor& descriptor)
    {
        const auto index = EnumValue(descriptor.type);
        if (index >= _byType.size())
            throw std::logic_error("Staff type descriptor has an out-of-range type");

        auto& slot = _byType[index];
        if (slot == &descriptor)
            return; // the same module registered again, e.g. by a second Context
        if (slot != nullptr)
            throw std::logic_error("Staff type already has a different descriptor");

        slot = &descriptor;
        _ordered.clear();
        for (const auto* entry : _byType)
        {
            if (entry != nullptr)
                _ordered.push_back(entry);
        }
    }

    const StaffTypeDescriptor* StaffTypeRegistry::find(StaffType type) const
    {
        const auto index = EnumValue(type);
        return index < _byType.size() ? _byType[index] : nullptr;
    }

    const StaffTypeDescriptor* StaffTypeRegistry::findByScriptName(std::string_view name) const
    {
        return FindIf(_ordered, [name](const StaffTypeDescriptor& d) { return d.scriptName == name; });
    }

    const StaffTypeDescriptor* StaffTypeRegistry::findByAnimationPeepType(AnimationPeepType type) const
    {
        return FindIf(_ordered, [type](const StaffTypeDescriptor& d) { return d.animationPeepType == type; });
    }

    const StaffTypeDescriptor* StaffTypeRegistry::findByAnimationObjectName(std::string_view name) const
    {
        return FindIf(_ordered, [name](const StaffTypeDescriptor& d) { return d.animationObjectName == name; });
    }

    StaffTypeRegistry& GetStaffTypeRegistry()
    {
        static StaffTypeRegistry registry = [] {
            StaffTypeRegistry core;
            core.add(kHandyman);
            core.add(kMechanic);
            core.add(kSecurity);
            core.add(kEntertainer);
            return core;
        }();
        return registry;
    }

    const StaffTypeDescriptor* FindStaffTypeDescriptor(StaffType type)
    {
        return GetStaffTypeRegistry().find(type);
    }
    std::vector<const StaffTypeDescriptor*> ModuleStaffTabRows(const StaffTypeRegistry& registry)
    {
        std::vector<const StaffTypeDescriptor*> rows;
        for (const auto* row : registry.all())
        {
            if (EnumValue(row->type) > EnumValue(StaffType::entertainer))
                rows.push_back(row);
        }
        return rows;
    }
} // namespace OpenRCT2
