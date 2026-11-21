/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../harness/ScriptedParkBuilder.h"
#include "../harness/ZooSim.h"
#include "ZooObjectives.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace OpenRCT2
{
    struct IStream;
}

/**
 * The three starter scenarios (D-1712): built by ScriptedParkBuilder, committed as .park files under
 * data/zoo/scenarios (installed to the data folder's scenario/zoo), and regenerated with
 * `openrct2-cli zoo scenarios <dir>`. Each has a scripted player that completes it (D-1711).
 */
namespace OpenRCT2::Zoo
{
    struct StarterScenario
    {
        std::string_view id; // file stem
        std::string_view name;
        std::string_view details;
        Scenario::Category category;
        ZooObjectiveSpec objective;
        money64 cash;
        money64 loan;
        money64 maxLoan;
        // Species object ids available from the start, and those waiting for research (D-1704).
        std::span<const std::string_view> invented;
        std::span<const std::string_view> uninvented;
        uint8_t researchFunding; // RESEARCH_FUNDING_*
        // The scenario's own pens, staff and animals' condition, on the shared spine park.
        void (*build)(ScriptedParkBuilder& builder);
        // The competent player (`player=1`); the medium one is MediumPlayer for every scenario.
        ScenarioPlayer (*player)();
        // M12 (D-2209): an advanced scenario starts in trouble on purpose; a starter one's pens can breed (D-2206).
        bool advanced{};
        // M12 (D-2208): the gate fee, the scenario's main income (the park's own default when 0).
        money64 entranceFee{};
        // M12 (D-2209): species the scenario leaves out altogether: unloaded, so neither bought nor researched.
        std::span<const std::string_view> absent{};
        // M18 (D-2809): ride and stall object ids open from the start, and those waiting for research.
        std::span<const std::string_view> ridesInvented{};
        std::span<const std::string_view> ridesUninvented{};
        // D-3460: rides and stalls researched after the aquarium and its species, in this order.
        std::span<const std::string_view> ridesLater{};
    };

    std::span<const StarterScenario> StarterScenarios();
    // nullptr for an unknown id.
    const StarterScenario* FindStarterScenario(std::string_view id);
    // The starter scenario a loaded park was made from, by its scenario name; nullptr for any other park.
    const StarterScenario* FindStarterScenarioFor(const GameState_t& gameState);
    // A PlayerLookup (zoo-sim `player=1|2`): the scenario's own competent player, or the generic medium one (D-2202).
    std::optional<ScenarioPlayer> FindStarterScenarioPlayer(const GameState_t& gameState, PlayerStrategy strategy);

    // Builds the scenario into the game state, seeded so the result is always the same.
    ScriptedParkResult BuildStarterScenario(GameState_t& gameState, IContext& context, const StarterScenario& scenario);
    // Saves the built scenario as it is committed: a fixed RNG state, the ordinary save compression.
    void ExportStarterScenario(GameState_t& gameState, IStream& stream);
    // Builds and saves every starter scenario as <dir>/<id>.park; returns an error, empty on success.
    std::string WriteStarterScenarios(IContext& context, const std::string& dir);
} // namespace OpenRCT2::Zoo
