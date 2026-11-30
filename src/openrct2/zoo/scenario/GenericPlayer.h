/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "ScenarioPlayers.h"

#include <cstdint>
#include <optional>

/**
 * M31 (D-3800, D-3805): the generic auto-player, `zoo-sim --set player=generic`. It plays any zoo park from its state and
 * its objective, through the same game actions a player has, and pays for everything: it never changes a sim rule.
 *
 * Each day it does the first of these it can:
 *  1. hire a vet while it has none, or one more for every kIllPerVet animals ill or hurt;
 *  2. hire a keeper for every kAnimalsPerKeeper animals;
 *  3. when the objective needs a species in an exhibit kind it has none in (requiredKind), house one there: build an
 *     aviary or a water exhibit, or stock an aquarium tank the park already has;
 *  4. (speciesCount) build an exhibit for a species the park does not keep yet, else stock a tank with one;
 *  5. (animalsBy, avgWelfareBy) buy an animal for the first pen below capacity (RestockStep's choice);
 *  6. build an exhibit beside a path (FindPenSite) for the species the objective favours.
 * S7b: a species gets a fenced pen (sized from its space) when it lives in one and needs no pool, else an aviary, else a
 * water exhibit (both the starters' 4x6, through Aviary and WaterExhibit). It never builds an aquarium or adds a tank.
 * Under birthsBy it builds another breeding-pair pen each day it can afford one, down to the reserve (accepted, S7 review).
 * Every purchase leaves kGenericReserve in hand, and it never borrows, so cash stays above zero.
 */
namespace OpenRCT2::Zoo
{
    // What every purchase leaves in hand, for the wages and feed that fall due before the gate takings come in.
    constexpr money64 kGenericReserve = 200.00_GBP;

    ScenarioPlayer GenericPlayer();

    /**
     * The first site, row by row from the map's north-west, for a `width` x `depth` pen: every tile owned, flat, dry,
     * at one height and bare (nothing on it but its surface, in no enclosure), with a rim tile whose neighbour across the
     * rim is a level, non-queue footpath at the same height that is joined to a park entrance over the park's own paths
     * (not the spawn path outside it, nor a road beyond the boundary). That tile is the gate. nullopt when there is none.
     */
    [[nodiscard]] std::optional<PenSite> FindPenSite(const GameState_t& gameState, int32_t width, int32_t depth);

    // A PlayerLookup for every zoo park: the generic player for `generic`, else the starter scenario's own.
    [[nodiscard]] std::optional<ScenarioPlayer> FindScenarioPlayer(const GameState_t& gameState, PlayerStrategy strategy);
} // namespace OpenRCT2::Zoo
