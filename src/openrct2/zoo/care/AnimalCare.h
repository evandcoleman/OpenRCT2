/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../object/AnimalObject.h"

#include <cstdint>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    /**
     * The game side of the care rules (D-2101): reads and writes Animal entities, in entity list order.
     *
     * Each tick and after a load (D-2104, D-2110): a carer must be a staff member on a treatment or recapture visit
     * (PeepState::tendingEnclosure); otherwise (gone, fired, or out of its visit), or when an animal in care has no
     * carer at all, the animal is let go where it stands (Animal::releaseFromCarer). Draws no randomness and moves
     * nothing.
     */
    void ReleaseAbandonedCare(GameState_t& gameState);

    struct CareDayResult
    {
        uint32_t illnesses{};
        uint32_t injuries{};
        uint32_t illnessDeaths{};
        uint32_t escapeesRemoved{};

        [[nodiscard]] bool changedPopulation() const
        {
            return illnessDeaths > 0 || escapeesRemoved > 0;
        }
    };

    /**
     * The daily care pass (D-2101), run by ZooModule just before the lifecycle pass (D-2118): every animal in entity list order goes
     * through AdvanceCareDay with ScenarioRand (one draw per animal of a species with a `care` block, none
     * otherwise), and the condition, its days and the days loose are written back. Then each ill animal whose health
     * has reached 0 dies through the lifecycle's removal path with a news item naming the cause (D-1906: a pregnancy
     * is lost with her), counted in careTotals.illnessDeaths and lifecycleTotals.deaths. An escapee whose days loose
     * reach kEscapeDeadlineDays is taken to a sanctuary: removed with a news item, counted in
     * careTotals.escapeesRemoved, not a death (D-2112). `illnessBoost` multiplies
     * the illness chance (the m11-sick harness scenario; 1 in play).
     */
    CareDayResult RunCareDay(GameState_t& gameState, const SpeciesLookup& speciesLookup, uint8_t illnessBoost = 1);
} // namespace OpenRCT2::Zoo
