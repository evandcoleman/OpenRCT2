/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#ifdef ENABLE_SCRIPTING

    #include "../Identifiers.h"
    #include "../core/EnumUtils.hpp"
    #include "../entity/EntityBase.h"

    #include <array>
    #include <quickjs.h>
    #include <vector>

namespace OpenRCT2::Scripting
{
    /**
     * A sim module's plugin-API class for one of its entity types (PLAN 1.6 M3; the zoo's
     * ScAnimal). The script engine registers the class with its own, and map.getEntity,
     * map.getAllEntities and map.getAllEntitiesOnTile wrap entities of the type with it. The
     * type's plugin name is its EntityTypeDescriptor::scriptName.
     */
    struct ScriptEntityBinding
    {
        EntityType type{ EntityType::null };
        void (*registerClass)(JSContext* ctx){};
        void (*unregisterClass)(){};
        JSValue (*wrap)(JSContext* ctx, EntityId id){};
    };

    class ScriptEntityBindingRegistry
    {
    public:
        // Throws std::logic_error if the type already has a different binding.
        void add(const ScriptEntityBinding& binding);
        [[nodiscard]] const ScriptEntityBinding* find(EntityType type) const;
        [[nodiscard]] const std::vector<const ScriptEntityBinding*>& all() const
        {
            return _ordered;
        }

    private:
        std::array<const ScriptEntityBinding*, EnumValue(EntityType::count)> _byType{};
        std::vector<const ScriptEntityBinding*> _ordered;
    };

    // Process-wide, like the entity-type registry.
    ScriptEntityBindingRegistry& GetScriptEntityBindingRegistry();
} // namespace OpenRCT2::Scripting

#endif
