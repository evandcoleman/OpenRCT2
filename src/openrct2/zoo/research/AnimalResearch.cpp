/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalResearch.h"

#include "../../GameState.h"
#include "../../OpenRCT2.h"
#include "../../config/Config.h"
#include "../../localisation/Formatter.h"
#include "../../localisation/StringIds.h"
#include "../../management/NewsItem.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    ResearchItem AnimalResearchItem(ObjectEntryIndex species)
    {
        return ResearchItem(Research::EntryType::animal, species, 0, ResearchCategory::module, 0);
    }

    bool IsSpeciesResearched(const GameState_t& gameState, ObjectEntryIndex species)
    {
        const auto& pending = gameState.researchItemsUninvented;
        return std::none_of(pending.begin(), pending.end(), [species](const ResearchItem& item) {
            return item.type == Research::EntryType::animal && item.entryIndex == species;
        });
    }

    bool IsSpeciesAvailable(const GameState_t& gameState, ObjectEntryIndex species)
    {
        return isInEditorMode() || gameState.cheats.ignoreResearchStatus || IsSpeciesResearched(gameState, species);
    }

    AnimalResearchProvider::AnimalResearchProvider(SpeciesLookup speciesLookup)
        : _speciesLookup(std::move(speciesLookup))
    {
    }

    Research::EntryType AnimalResearchProvider::entryType() const
    {
        return Research::EntryType::animal;
    }

    ObjectType AnimalResearchProvider::objectType() const
    {
        return ObjectType::animal;
    }

    ResearchCategory AnimalResearchProvider::category() const
    {
        return ResearchCategory::module;
    }

    bool AnimalResearchProvider::exists(ObjectEntryIndex index) const
    {
        return _speciesLookup(index) != nullptr;
    }

    bool AnimalResearchProvider::isInvented(const GameState_t& gameState, ObjectEntryIndex index) const
    {
        return IsSpeciesResearched(gameState, index);
    }

    StringId AnimalResearchProvider::name(const ResearchItem& item) const
    {
        const auto* species = _speciesLookup(item.entryIndex);
        return species != nullptr ? species->getNameStringId() : kStringIdEmpty;
    }

    StringId AnimalResearchProvider::categoryName() const
    {
        return STR_ZOO_RESEARCH_CATEGORY_ANIMALS;
    }

    StringId AnimalResearchProvider::inventionString() const
    {
        return STR_ZOO_RESEARCH_NEW_ANIMALS;
    }

    void AnimalResearchProvider::onInvented(GameState_t& gameState, const ResearchItem& item) const
    {
        if (gSilentResearch || !Config::Get().notifications.rideResearched)
            return;
        Formatter ft;
        ft.Add<StringId>(name(item));
        gameState.park.newsItems.addItemToQueue(News::ItemType::blank, STR_ZOO_NEWS_NEW_SPECIES, 0, ft);
    }
} // namespace OpenRCT2::Zoo
