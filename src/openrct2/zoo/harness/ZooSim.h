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

    /**
     * One headless zoo run (PLAN 4.1, D-113). The CLI (`openrct2-cli zoo-sim`) and the
     * gtests both call RunZooSim in-process, so they can never drift apart.
     */
    struct ZooSimConfig
    {
        // A .park path, or "scripted:<name>" for a ScriptedParkBuilder scenario.
        std::string source;
        uint32_t days{ 30 };
        uint64_t seed{ 1 };
        uint32_t sampleEveryDays{ 1 };
        // Where to save the park after the run, if anywhere.
        std::optional<std::string> savePark;
        // key=value settings, see ZooSimOverrideKeys(). Scenario keys only apply to scripted parks.
        std::vector<std::pair<std::string, std::string>> overrides;
        // Records an invariant violation per tick it fails (CLI --check; exit code 2).
        bool check{};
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
