/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../sim/ResearchProvider.h"
#include "../object/AnimalObject.h"

namespace OpenRCT2::Zoo
{
    // The research item for one species (Research::EntryType::animal, ResearchCategory::module).
    [[nodiscard]] ResearchItem AnimalResearchItem(ObjectEntryIndex species);

    /**
     * D-1704: a species is researched unless it waits in the uninvented research list, so parks and
     * saves from before research (no animal items at all) offer every species.
     */
    [[nodiscard]] bool IsSpeciesResearched(const GameState_t& gameState, ObjectEntryIndex species);

    // D-1705: what placement allows: researched, or anything in the editor or with the research cheat.
    [[nodiscard]] bool IsSpeciesAvailable(const GameState_t& gameState, ObjectEntryIndex species);

    class AnimalResearchProvider final : public Sim::IResearchEntryProvider
    {
    public:
        explicit AnimalResearchProvider(SpeciesLookup speciesLookup);

        [[nodiscard]] Research::EntryType entryType() const override;
        [[nodiscard]] ObjectType objectType() const override;
        [[nodiscard]] ResearchCategory category() const override;
        [[nodiscard]] bool exists(ObjectEntryIndex index) const override;
        [[nodiscard]] bool isInvented(const GameState_t& gameState, ObjectEntryIndex index) const override;
        [[nodiscard]] StringId name(const ResearchItem& item) const override;
        [[nodiscard]] StringId categoryName() const override;
        [[nodiscard]] StringId inventionString() const override;
        // Posts "New species available" (a blank news item: research news would open a ride or scenery).
        void onInvented(GameState_t& gameState, const ResearchItem& item) const override;

    private:
        SpeciesLookup _speciesLookup;
    };
} // namespace OpenRCT2::Zoo
