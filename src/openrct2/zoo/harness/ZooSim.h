/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/JsonFwd.hpp"
#include "ZooSimStats.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct IContext;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    constexpr std::string_view kScriptedParkPrefix = "scripted:";

    class ScriptedParkBuilder;

    /**
     * One move of a scripted player (D-1711). Steps run in order at day boundaries (the start of the
     * run included), each once; a step waits until `ready` holds, and later steps wait for it. `act`
     * plays through a builder attached to the running park (game actions, as a player would). A step
     * that `repeats` (M12) plays on every day it is ready, at most once a day, and holds the steps after
     * it back for good.
     */
    struct PlayerStep
    {
        std::string name;
        // Null means ready at once.
        std::function<bool(const GameState_t&)> ready;
        std::function<void(ScriptedParkBuilder&)> act;
        bool repeats{};
    };
    using ScenarioPlayer = std::vector<PlayerStep>;

    // M12 (D-2202): who plays a scenario (`--set player=0|1|2`). Do-nothing plays no step at all; competent is the
    // scenario's own player (player=1, as in M7); medium is the generic restock-and-vet player.
    enum class PlayerStrategy : uint8_t
    {
        doNothing = 0,
        competent = 1,
        medium = 2,
        // M31 (D-3805): the generic auto-player (`player=generic`), for any zoo park.
        generic = 3,
    };
    // The player for the park just loaded or built; nullopt when it has none for that strategy.
    using PlayerLookup = std::function<std::optional<ScenarioPlayer>(const GameState_t&, PlayerStrategy)>;

    // A player step that ran, and the run day it ran on (0: before the first day).
    struct ZooSimPlayerStepRun
    {
        std::string name;
        uint32_t day{};
    };

    /**
     * One headless zoo run (PLAN 4.1, D-113). The CLI (`openrct2-cli zoo-sim`) and the
     * gtests both call RunZooSim in-process, so they can never drift apart.
     */
    struct ZooSimConfig
    {
        // A .park path, or "scripted:<name>" for a ScriptedParkBuilder scenario.
        std::string source;
        // Load the .park as a scenario (ScenarioBegin runs: objective, cash and research start afresh).
        bool asScenario{};
        // Steps to play; when empty, `player=1` or `player=2` asks playerLookup for the park's own player.
        ScenarioPlayer player;
        PlayerLookup playerLookup;
        uint32_t days{ 30 };
        uint64_t seed{ 1 };
        uint32_t sampleEveryDays{ 1 };
        // Where to save the park after the run, if anywhere.
        std::optional<std::string> savePark;
        // key=value settings, see ZooSimOverrideKeys(). Scenario keys only apply to scripted parks.
        std::vector<std::pair<std::string, std::string>> overrides;
        // Records an invariant violation per tick it fails (CLI --check; exit code 2).
        bool check{};
        // Ends the run on the day the objective is decided (completedDay), after that day's sample. Test-harness only;
        // the simulation is untouched. Off by default, so a run plays all `days`.
        bool stopWhenObjectiveMet{};
        // Called after every game tick (tests trace per-tick invariants through it).
        std::function<void(GameState_t&)> traceSink;
    };

    struct ZooSimResult
    {
        bool success{};
        std::string error;
        ZooSimMeta meta;
        ZooSimSnapshot final;
        std::vector<ZooSimDaySample> daily;
        std::vector<ZooSimPlayerStepRun> playerSteps;
        // First violations found when ZooSimConfig::check is set (capped), plus the total.
        std::vector<std::string> violations;
        uint32_t violationCount{};
    };

    // The keys --set accepts, with a one-line description each.
    const std::vector<std::pair<std::string_view, std::string_view>>& ZooSimOverrideKeys();

    // Builds or loads the park, seeds the RNG, then ticks until `days` day boundaries have passed.
    ZooSimResult RunZooSim(IContext& context, const ZooSimConfig& config);

    // Housed animals must stand on a tile of their own enclosure. nullopt when every animal does.
    std::optional<std::string> CheckAnimalsHoused(GameState_t& gameState);

    // Stats JSON, schema v1 (PLAN 4.3).
    json_t ZooSimStatsToJson(const ZooSimResult& result);
    // Sorted keys, two-space indent, trailing newline: byte-identical for identical runs.
    std::string ZooSimStatsToString(const ZooSimResult& result);
} // namespace OpenRCT2::Zoo
