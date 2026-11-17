/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ResearchProvider.h"

#include "../Diagnostic.h"
#include "../core/EnumUtils.hpp"

#include <algorithm>

namespace OpenRCT2::Sim
{
    bool ResearchRegistry::add(const IResearchEntryProvider& provider)
    {
        const auto type = provider.entryType();
        const bool isCoreType = type == Research::EntryType::ride || type == Research::EntryType::scenery;
        const bool clashes = forEntryType(type) != nullptr || forObjectType(provider.objectType()) != nullptr;
        if (isCoreType || clashes || provider.category() != ResearchCategory::module)
        {
            LOG_ERROR("Refusing module research provider for entry type %u", EnumValue(type));
            return false;
        }
        _providers.push_back(&provider);
        return true;
    }

    const IResearchEntryProvider* ResearchRegistry::forEntryType(Research::EntryType type) const
    {
        auto it = std::find_if(_providers.begin(), _providers.end(), [type](auto* p) { return p->entryType() == type; });
        return it == _providers.end() ? nullptr : *it;
    }

    const IResearchEntryProvider* ResearchRegistry::forObjectType(ObjectType type) const
    {
        auto it = std::find_if(_providers.begin(), _providers.end(), [type](auto* p) { return p->objectType() == type; });
        return it == _providers.end() ? nullptr : *it;
    }

    const IResearchEntryProvider* ResearchRegistry::forCategory(ResearchCategory category) const
    {
        auto it = std::find_if(
            _providers.begin(), _providers.end(), [category](auto* p) { return p->category() == category; });
        return it == _providers.end() ? nullptr : *it;
    }
} // namespace OpenRCT2::Sim
