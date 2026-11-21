/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AwardProvider.h"

#include "../Diagnostic.h"
#include "../core/EnumUtils.hpp"

#include <algorithm>
#include <string_view>

namespace OpenRCT2::Sim
{
    static_assert(kFirstModuleAward < kAwardTypeLimit);

    bool AwardRegistry::add(const IAwardProvider& provider)
    {
        const auto descriptors = provider.descriptors();
        for (size_t i = 0; i < descriptors.size(); i++)
        {
            const auto id = EnumValue(descriptors[i].id);
            const auto clashes = find(descriptors[i].id) != nullptr
                || std::any_of(descriptors.begin(), descriptors.begin() + i,
                               [&](const ModuleAwardDescriptor& other) { return other.id == descriptors[i].id; });
            if (id < kFirstModuleAward || id >= kAwardTypeLimit || clashes)
            {
                LOG_ERROR("Refusing module award provider: award id %u is reserved, out of range or taken", id);
                return false;
            }
        }
        for (const auto& descriptor : descriptors)
            _entries.push_back(Entry{ descriptor, &provider });
        return true;
    }

    const ModuleAwardDescriptor* AwardRegistry::find(AwardType type) const
    {
        auto it = std::find_if(_entries.begin(), _entries.end(), [type](const Entry& e) { return e.descriptor.id == type; });
        return it == _entries.end() ? nullptr : &it->descriptor;
    }

    std::optional<ImageIndex> AwardRegistry::icon(AwardType type) const
    {
        auto it = std::find_if(_entries.begin(), _entries.end(), [type](const Entry& e) { return e.descriptor.id == type; });
        if (it == _entries.end())
            return std::nullopt;
        return it->provider->icon(it->descriptor);
    }

    const ModuleAwardDescriptor* AwardRegistry::findByScriptName(std::string_view name) const
    {
        auto it = std::find_if(_entries.begin(), _entries.end(), [name](const Entry& e) {
            return e.descriptor.scriptName != nullptr && name == e.descriptor.scriptName;
        });
        return it == _entries.end() ? nullptr : &it->descriptor;
    }

    AwardTypes IAwardProvider::earned(const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const
    {
        AwardTypes result;
        for (const auto& descriptor : descriptors())
        {
            if (!active.has(descriptor.id) && deserved(descriptor.id, gameState, park, active))
                result.set(descriptor.id);
        }
        return result;
    }

    std::optional<AwardType> AwardRegistry::candidateForMonth(
        uint32_t monthsElapsed, const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const
    {
        // Each provider is asked once, however many awards it has.
        std::vector<const IAwardProvider*> asked;
        AwardTypes earned;
        for (const auto& entry : _entries)
        {
            if (std::find(asked.begin(), asked.end(), entry.provider) != asked.end())
                continue;
            asked.push_back(entry.provider);
            const auto fromProvider = entry.provider->earned(gameState, park, active);
            for (const auto& other : _entries)
            {
                if (other.provider == entry.provider && fromProvider.has(other.descriptor.id) && !active.has(other.descriptor.id))
                    earned.set(other.descriptor.id);
            }
        }

        std::vector<AwardType> inOrder;
        for (const auto& entry : _entries)
        {
            if (earned.has(entry.descriptor.id))
                inOrder.push_back(entry.descriptor.id);
        }
        if (inOrder.empty())
            return std::nullopt;
        return inOrder[monthsElapsed % inOrder.size()];
    }

    bool AwardRegistry::deserved(
        AwardType type, const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const
    {
        auto it = std::find_if(_entries.begin(), _entries.end(), [type](const Entry& e) { return e.descriptor.id == type; });
        return it != _entries.end() && it->provider->deserved(type, gameState, park, active);
    }
} // namespace OpenRCT2::Sim
