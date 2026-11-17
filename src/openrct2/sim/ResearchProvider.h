/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../management/Research.h"

#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
}

/**
 * Generic research seam (D-1704). Upstream research knows two kinds of item, rides and scenery
 * groups; a module adds its own kind (an entry type of its own, all in ResearchCategory::module)
 * and answers what upstream answers for the other two: whether an object of its type is invented,
 * the item's name and category strings, and what happens when one is invented. Items of an entry
 * type no provider claims are dropped by ResearchFix. Nothing here may name a specific module.
 */
namespace OpenRCT2::Sim
{
    class IResearchEntryProvider
    {
    public:
        virtual ~IResearchEntryProvider() = default;

        // The research item type this provider owns (never ride or scenery).
        [[nodiscard]] virtual Research::EntryType entryType() const = 0;
        // The object type of the items' entry indices.
        [[nodiscard]] virtual ObjectType objectType() const = 0;
        [[nodiscard]] virtual ResearchCategory category() const = 0;
        // Whether `index` is a loaded object of objectType().
        [[nodiscard]] virtual bool exists(ObjectEntryIndex index) const = 0;
        // ResearchIsInvented for objectType().
        [[nodiscard]] virtual bool isInvented(const GameState_t& gameState, ObjectEntryIndex index) const = 0;
        [[nodiscard]] virtual StringId name(const ResearchItem& item) const = 0;
        // The research window's category label and the inventions list's group label.
        [[nodiscard]] virtual StringId categoryName() const = 0;
        [[nodiscard]] virtual StringId inventionString() const = 0;
        // After the item has moved to the invented list: unlock it, post news.
        virtual void onInvented(GameState_t& gameState, const ResearchItem& item) const = 0;
    };

    class ResearchRegistry
    {
    public:
        /**
         * Refuses (false, logged) a provider for ride or scenery items, for an entry type or object type
         * another provider has, or outside ResearchCategory::module. The provider must outlive the
         * registry's use of it (modules own their providers).
         */
        bool add(const IResearchEntryProvider& provider);

        [[nodiscard]] const IResearchEntryProvider* forEntryType(Research::EntryType type) const;
        [[nodiscard]] const IResearchEntryProvider* forObjectType(ObjectType type) const;
        [[nodiscard]] const IResearchEntryProvider* forCategory(ResearchCategory category) const;

        [[nodiscard]] bool empty() const
        {
            return _providers.empty();
        }

        // Every provider, in registration order.
        [[nodiscard]] const std::vector<const IResearchEntryProvider*>& all() const
        {
            return _providers;
        }

    private:
        std::vector<const IResearchEntryProvider*> _providers;
    };
} // namespace OpenRCT2::Sim
