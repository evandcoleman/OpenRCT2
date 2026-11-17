/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef ENABLE_SCRIPTING

    #include "ScriptEntityBindings.h"

    #include <stdexcept>

namespace OpenRCT2::Scripting
{
    void ScriptEntityBindingRegistry::add(const ScriptEntityBinding& binding)
    {
        const auto index = EnumValue(binding.type);
        if (index >= _byType.size())
            throw std::logic_error("Script entity binding has an out-of-range type");

        auto& slot = _byType[index];
        if (slot == &binding)
            return; // the same module registered again, e.g. by a second Context
        if (slot != nullptr)
            throw std::logic_error("Entity type already has a different script binding");

        slot = &binding;
        _ordered.clear();
        for (const auto* entry : _byType)
        {
            if (entry != nullptr)
                _ordered.push_back(entry);
        }
    }

    const ScriptEntityBinding* ScriptEntityBindingRegistry::find(EntityType type) const
    {
        const auto index = EnumValue(type);
        return index < _byType.size() ? _byType[index] : nullptr;
    }

    ScriptEntityBindingRegistry& GetScriptEntityBindingRegistry()
    {
        static ScriptEntityBindingRegistry registry;
        return registry;
    }
} // namespace OpenRCT2::Scripting

#endif
