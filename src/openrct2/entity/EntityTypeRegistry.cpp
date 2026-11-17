/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EntityTypeRegistry.h"

#include "Duck.h"

#include <algorithm>
#include <stdexcept>

namespace OpenRCT2
{
    void EntityTypeRegistry::add(const EntityTypeDescriptor& descriptor)
    {
        const auto index = EnumValue(descriptor.type);
        if (index >= _byType.size())
            throw std::logic_error("Entity type descriptor has an out-of-range type");

        auto& slot = _byType[index];
        if (slot == &descriptor)
            return; // the same module registered again, e.g. by a second Context
        if (slot != nullptr)
            throw std::logic_error("Entity type already has a different descriptor");

        slot = &descriptor;
        _ordered.clear();
        for (const auto* entry : _byType)
        {
            if (entry != nullptr)
                _ordered.push_back(entry);
        }
    }

    const EntityTypeDescriptor* EntityTypeRegistry::find(EntityType type) const
    {
        const auto index = EnumValue(type);
        return index < _byType.size() ? _byType[index] : nullptr;
    }

    EntityTypeRegistry& GetEntityTypeRegistry()
    {
        static EntityTypeRegistry registry = [] {
            EntityTypeRegistry core;
            core.add(GetDuckEntityTypeDescriptor());
            return core;
        }();
        return registry;
    }

    const EntityTypeDescriptor* FindEntityTypeDescriptor(EntityType type)
    {
        return GetEntityTypeRegistry().find(type);
    }
} // namespace OpenRCT2
