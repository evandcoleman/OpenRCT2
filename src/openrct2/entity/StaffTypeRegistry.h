/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/EnumMap.hpp"
#include "../core/EnumUtils.hpp"
#include "../core/Money.hpp"
#include "../drawing/Colour.h"
#include "../localisation/StringIdType.h"
#include "../peep/PeepAnimations.h"
#include "Staff.h"

#include <array>
#include <optional>
#include <string_view>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;

    /**
     * One staff type as a table row (PLAN 1.6, ARCHITECTURE 14.3): what the core used to find
     * in `switch (assignedStaffType)`. The four upstream types are core rows; a sim module adds
     * its own (the zoo's zookeeper) into the slot its StaffType id reserves, since that id is
     * saved with every staff member.
     */
    struct StaffTypeDescriptor
    {
        StaffType type{ StaffType::count };
        // The plugin API's staff.staffType.
        std::string_view scriptName{};
        AnimationPeepType animationPeepType{};
        // The "peepType" a peep_animations object gives for this staff type.
        std::string_view animationObjectName{};
        // Animations the type may use; null for the core rows, whose maps live in PeepAnimations.cpp.
        const EnumMap<PeepAnimationType>* availableAnimations{};
        money64 wage{};
        // Same contract as Staff::doPathFinding: false when a new destination was set.
        bool (*doPathFinding)(Staff& staff){};
        Drawing::Colour (*colour)(const GameState_t& gameState){};
        // Optional: updates a peep state only this type enters. Returns false if it is not one.
        bool (*updateState)(Staff& staff){};
        // Optional: the staff list's and staff window's action text for a state only this type enters (M13, D-2305).
        // nullopt keeps the core's wording ("Walking").
        std::optional<StringId> (*describeAction)(const Staff& staff){};
        // A module row's strings (the core rows keep their own tables): the default name, formatted with the staff
        // number ("Vet {INT32}"), the staff list's plural and singular, and the hire button's text (M11, D-2110).
        StringId nameStringId{ kStringIdNone };
        StringId pluralStringId{ kStringIdNone };
        StringId singularStringId{ kStringIdNone };
        StringId hireStringId{ kStringIdNone };
    };

    class StaffTypeRegistry
    {
    public:
        // Throws std::logic_error if the slot already holds a different descriptor.
        void add(const StaffTypeDescriptor& descriptor);
        [[nodiscard]] const StaffTypeDescriptor* find(StaffType type) const;
        [[nodiscard]] const StaffTypeDescriptor* findByScriptName(std::string_view name) const;
        [[nodiscard]] const StaffTypeDescriptor* findByAnimationPeepType(AnimationPeepType type) const;
        [[nodiscard]] const StaffTypeDescriptor* findByAnimationObjectName(std::string_view name) const;
        [[nodiscard]] const std::vector<const StaffTypeDescriptor*>& all() const
        {
            return _ordered;
        }

    private:
        std::array<const StaffTypeDescriptor*, EnumValue(StaffType::count)> _byType{};
        std::vector<const StaffTypeDescriptor*> _ordered;
    };

    // Process-wide, like the StaffType ids it indexes. The four core rows are always present.
    StaffTypeRegistry& GetStaffTypeRegistry();

    // Shorthand for GetStaffTypeRegistry().find(type).
    const StaffTypeDescriptor* FindStaffTypeDescriptor(StaffType type);

    // The staff list's module tabs (D-2115): the rows past the four core types, which keep their fixed tabs, in
    // StaffType order.
    [[nodiscard]] std::vector<const StaffTypeDescriptor*> ModuleStaffTabRows(const StaffTypeRegistry& registry);
} // namespace OpenRCT2
