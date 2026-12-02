/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../GameState.h"
#include "../../management/Research.h"
#include "../../object/ObjectManager.h"
#include "../aquarium/AquariumRules.h"
#include "../aquarium/AquariumState.h"
#include "../aquarium/HouseTheme.h"

#include <optional>
#include <vector>

namespace OpenRCT2::Zoo
{
    /**
     * D-3831: an animal house (or the aquarium) is only on offer where a species can live in it, and researching the
     * building brings one species with it.
     *
     * "Can live in it" is the placement rule the game already has: the species belongs to the house's theme (its
     * `themes`, D-3768) and lives in a kind of display the house's theme allows (`kinds`, ThemeAllows). A tank species
     * of the legacy `aquarium` block carries the aquarium theme. Nothing here is a second table.
     */
    [[nodiscard]] bool HouseHolds(HouseTheme theme, const DisplaySpeciesTraits& species);

    // Rule 1: the species researching a building of `theme` brings with it: the first item of `uninvented`, in list
    // order, that is a species the building can hold. Empty when none waits.
    [[nodiscard]] std::optional<ResearchItem> BundledSpecies(
        HouseTheme theme, const std::vector<ResearchItem>& uninvented, const TankSpeciesLookup& traits);

    struct GateHouse
    {
        ResearchItem item; // the building's research item
        HouseTheme theme{};
        bool built{};      // a ride of it stands in the park
    };

    struct GateSpecies
    {
        ObjectEntryIndex entry{};
        DisplaySpeciesTraits traits;
    };

    struct HouseGateInput
    {
        std::vector<GateHouse> houses;
        // Every loaded species that lives in a house or aquarium (the species of a pen are not here).
        std::vector<GateSpecies> species;
        // The research list as it stands, in order, with no building in it. A species of `species` that is not here
        // is available at the start.
        std::vector<ResearchItem> research;
    };

    struct HouseGatePlan
    {
        std::vector<ObjectEntryIndex> invented; // buildings on offer from the start (built, or a species is available)
        std::vector<ObjectEntryIndex> researched; // buildings that wait in the research list
        std::vector<ObjectEntryIndex> unload;   // buildings no species could ever live in: out of the scenario
        // The research list with each researched building just before the first species it can hold, so no house-only
        // species waits ahead of every building that can hold it (rule 2).
        std::vector<ResearchItem> research;
        // House-only species that no available or researched building can hold (empty in a consistent scenario).
        std::vector<ObjectEntryIndex> stranded;
    };

    // Rules 2 and 3 (D-3831).
    [[nodiscard]] HouseGatePlan PlanHouseResearch(const HouseGateInput& input);

    // The planner's input read from a park: every loaded aquarium-type ride object (the aquarium and the houses), every
    // loaded species that lives in a house, and the research list without the buildings.
    [[nodiscard]] HouseGateInput CollectHouseGateInput(IObjectManager& objects, const GameState_t& gameState);
    // Puts a plan into the park: buildings in `invented` are available, `unload` ones leave the scenario, and the
    // research list becomes the plan's.
    void ApplyHouseGate(IObjectManager& objects, GameState_t& gameState, const HouseGatePlan& plan);
} // namespace OpenRCT2::Zoo
