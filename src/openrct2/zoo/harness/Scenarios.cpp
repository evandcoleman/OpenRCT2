/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Scenarios.h"

#include <algorithm>
#include <array>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // D-802: free entry instead of PLAN's £10. £10 is above one capybara pen's value for money
        // (B-301 note), so no guests come; at £5 the zoo fills but the animal-less control gets 0-1
        // guests, which makes the happiness comparison against it meaningless. Balance is M2.
        constexpr money64 kM1EntranceFee = 0;
        constexpr uint32_t kM1Animals = 3;
        constexpr uint32_t kM1Keepers = 1;

        // The pen's north-west corner is fixed at (11, 14), inside the path loop (10..16, 13..19), so
        // its north and west fences always face a path (view edges and the feed point). At the full
        // 5x5 size every inner loop tile is a view edge. Animals start on the pen's middle row.
        constexpr TileCoordsXY kPenMin{ 11, 14 };
        // The zoo's own fence: it carries its images, so it also draws under ZOO_NO_RCT2.
        constexpr std::string_view kM1FenceObject = "zoo.wall.fence_wood";
        // M4: the M1 pen gains one trough and one log (D-1008).
        constexpr uint32_t kM1Troughs = 1;
        constexpr uint32_t kM1EnrichmentItems = 1;

        void PlaceAnimals(ScriptedParkBuilder& builder, const TileCoordsXY& penMax, uint32_t count)
        {
            // Row by row from the middle row, wrapping round the pen (tiles may hold several animals).
            const auto penWidth = penMax.x - kPenMin.x + 1;
            const auto penHeight = penMax.y - kPenMin.y + 1;
            const auto startRow = penHeight / 2;
            for (int32_t i = 0; i < static_cast<int32_t>(count); i++)
            {
                const auto row = (startRow + i / penWidth) % penHeight;
                builder.animal({ kPenMin.x + i % penWidth, kPenMin.y + row });
            }
        }

        void PlaceHabitat(ScriptedParkBuilder& builder, const TileCoordsXY& penMax, const ScenarioOptions& options)
        {
            // Corners first, away from the feed point on the north-west fences.
            for (uint32_t i = 0; i < options.troughs; i++)
                builder.scenery({ penMax.x - static_cast<int32_t>(i), penMax.y }, kTroughObject);
            for (uint32_t i = 0; i < options.enrichmentItems; i++)
                builder.scenery({ penMax.x - static_cast<int32_t>(i), kPenMin.y }, kEnrichmentLogObject);
        }

        /**
         * PLAN 7 step 13: a 32x32 flat park. Guests spawn at (1,16) outside the park, enter at
         * (3,16) and walk a stub to a path loop around one fenced pen (5x5 unless penSize says
         * otherwise).
         */
        ScriptedParkResult BuildM1Park(GameState_t& gameState, IContext& context, const ScenarioOptions& options)
        {
            const auto side = static_cast<int32_t>(std::clamp(options.penSize, kMinPenSize, kMaxPenSize));
            const TileCoordsXY penMax{ kPenMin.x + side - 1, kPenMin.y + side - 1 };
            ScriptedParkBuilder builder(gameState, context);
            builder.map(32, 32)
                .flatLand(14)
                .ownAll()
                .unown({ 1, 16 }, { 2, 16 })
                .parkEntrance({ 3, 16 }, 2)
                .pathLine({ 1, 16 }, { 2, 16 })
                .peepSpawn({ 1, 16 }, 0)
                .pathLine({ 4, 16 }, { 10, 16 })
                .pathLine({ 10, 13 }, { 16, 13 })
                .pathLine({ 16, 13 }, { 16, 19 })
                .pathLine({ 16, 19 }, { 10, 19 })
                .pathLine({ 10, 19 }, { 10, 13 })
                .fenceRect(kPenMin, penMax, kM1FenceObject);
            PlaceHabitat(builder, penMax, options);
            PlaceAnimals(builder, penMax, options.animals);
            // An escape: the west fence panel on the middle row opens onto the path loop.
            if (options.openPen)
                builder.removeFence({ kPenMin.x, kPenMin.y + side / 2 }, 0);
            for (uint32_t i = 0; i < options.keepers; i++)
                builder.zookeeper();
            return builder.entranceFee(options.entranceFee).openPark().finish();
        }

        constexpr ScenarioOptions kM1Defaults{ kM1Animals, kM1Keepers, kM1EntranceFee, kM1Troughs, kM1EnrichmentItems, 5, false };

        constexpr ScenarioOptions With(ScenarioOptions options, auto&& change)
        {
            change(options);
            return options;
        }

        constexpr std::array kScenarios{
            ScriptedScenario{ "m1-capybara",
                              "32x32 loop park, one 5x5 pen with 3 capybaras, a trough and a log, 1 zookeeper, free entry",
                              kM1Defaults, BuildM1Park },
            ScriptedScenario{ "m1-control", "m1-capybara without the animals (the happiness baseline)",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.animals = 0; }), BuildM1Park },
            ScriptedScenario{ "m4-no-water", "m1-capybara without the trough",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.troughs = 0; }), BuildM1Park },
            ScriptedScenario{ "m4-no-enrichment", "m1-capybara without the log",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.enrichmentItems = 0; }), BuildM1Park },
            ScriptedScenario{ "m4-small-pen", "m1-capybara with the 3 capybaras in a 2x2 pen",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.penSize = 2; }), BuildM1Park },
            ScriptedScenario{ "m4-escape", "m1-capybara with a west fence panel removed after the animals are in",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.openPen = true; }), BuildM1Park },
        };
    } // namespace

    std::span<const ScriptedScenario> ScriptedScenarios()
    {
        return kScenarios;
    }

    const ScriptedScenario* FindScriptedScenario(std::string_view name)
    {
        const auto it = std::find_if(
            kScenarios.begin(), kScenarios.end(), [name](const ScriptedScenario& s) { return s.name == name; });
        return it == kScenarios.end() ? nullptr : &*it;
    }
} // namespace OpenRCT2::Zoo
