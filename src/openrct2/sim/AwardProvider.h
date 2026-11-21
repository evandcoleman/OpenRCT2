/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../management/Award.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    namespace Park
    {
        struct ParkData;
    }
} // namespace OpenRCT2

/**
 * Generic award seam (D-1708). A module adds park awards next to upstream's: each has an id in the
 * range upstream leaves free in the 32-bit active-award set, its own texts and icon, and a check.
 * Upstream's monthly random pick is unchanged; module awards are offered after it, one per month,
 * rotating over the awards the park currently earns, without drawing random numbers. Nothing here may name a specific module.
 */
namespace OpenRCT2::Sim
{
    // The first id a module may use: upstream's ids stop just before it.
    constexpr uint16_t kFirstModuleAward = static_cast<uint16_t>(AwardType::count);
    // One past the last usable id: active awards are a 32-bit set.
    constexpr uint16_t kAwardTypeLimit = 32;

    struct ModuleAwardDescriptor
    {
        AwardType id;
        bool positive;
        StringId text;
        StringId news;
        ImageIndex icon;
        // The name the plugin API uses for the award type.
        const char* scriptName;
    };

    class IAwardProvider
    {
    public:
        virtual ~IAwardProvider() = default;

        [[nodiscard]] virtual std::span<const ModuleAwardDescriptor> descriptors() const = 0;
        // Whether the park deserves `id` now. `active` holds every award the park has, upstream's too.
        [[nodiscard]] virtual bool deserved(
            AwardType id, const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const
            = 0;
        // The awards of this provider the park deserves now and does not hold, for the monthly rotation. The default
        // asks `deserved` for every descriptor; a provider whose checks share work overrides it to do that work once.
        [[nodiscard]] virtual AwardTypes earned(const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const;
        // The image the award is drawn with. The descriptor's icon is the fallback; a provider whose icons live in a
        // loadable object resolves the live image index here, since an object's base image moves from load to load.
        [[nodiscard]] virtual ImageIndex icon(const ModuleAwardDescriptor& descriptor) const
        {
            return descriptor.icon;
        }
    };

    class AwardRegistry
    {
    public:
        /**
         * Adds every award of the provider, or none: refuses the provider (false, logged) when any id is
         * below kFirstModuleAward, at or above kAwardTypeLimit, or already registered. The provider must
         * outlive the registry's use of it (modules own their providers).
         */
        bool add(const IAwardProvider& provider);

        [[nodiscard]] const ModuleAwardDescriptor* find(AwardType type) const;
        // The award's image as its provider resolves it now; nullopt for an id nobody registered.
        [[nodiscard]] std::optional<ImageIndex> icon(AwardType type) const;
        [[nodiscard]] const ModuleAwardDescriptor* findByScriptName(std::string_view name) const;

        // The award offered this month (D-3540): the awards that are earned (deserved and not active), in registration
        // order, one per month round-robin over that set. No random numbers; nullopt when nothing is earned.
        [[nodiscard]] std::optional<AwardType> candidateForMonth(
            uint32_t monthsElapsed, const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const;

        [[nodiscard]] bool deserved(
            AwardType type, const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const;

        [[nodiscard]] bool empty() const
        {
            return _entries.empty();
        }

        [[nodiscard]] size_t size() const
        {
            return _entries.size();
        }

    private:
        struct Entry
        {
            ModuleAwardDescriptor descriptor;
            const IAwardProvider* provider;
        };

        std::vector<Entry> _entries;
    };
} // namespace OpenRCT2::Sim
