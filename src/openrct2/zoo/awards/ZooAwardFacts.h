/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "ZooAwards.h"

#include <span>

/**
 * Facts the exhibit awards read from the zoo's state (D-3545..D-3547). Each takes the facts so far and returns them with
 * its own fields filled in, so CollectZooAwardFacts stays a list of steps.
 */
namespace OpenRCT2::Zoo
{
    // Animals born in the zoo within kBreedingWindowMonths, and their species (D-3545).
    [[nodiscard]] ZooAwardFacts WithBirthFacts(ZooAwardFacts facts, const GameState_t& gameState);
    // The open aquarium that does best.
    [[nodiscard]] ZooAwardFacts WithAquariumFacts(ZooAwardFacts facts, const GameState_t& gameState);
    // Encounter sessions, selling kiosks and whether the welfare cap is held (D-3546).
    [[nodiscard]] ZooAwardFacts WithEncounterFacts(ZooAwardFacts facts, const GameState_t& gameState);
    // The aviary or water exhibit that does best, by welfare and the guests who have viewed it.
    [[nodiscard]] ZooAwardFacts WithWalkThroughFacts(ZooAwardFacts facts, const GameState_t& gameState);

    // One aquarium as the award sees it.
    struct AquariumAwardFacts
    {
        uint32_t stockedTanks{};
        uint32_t tankKinds{};
        uint32_t species{};
        uint8_t minCondition{ 255 };
    };
    // The aquarium that earns the award if any does, else the one with the most stocked tanks (then the most species).
    // An empty list gives no tanks.
    [[nodiscard]] AquariumAwardFacts BestAquarium(std::span<const AquariumAwardFacts> aquariums);
    // Whether one aquarium meets every aquarium threshold.
    [[nodiscard]] bool AquariumEarnsAward(const AquariumAwardFacts& aquarium);
} // namespace OpenRCT2::Zoo
