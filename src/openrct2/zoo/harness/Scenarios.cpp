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

        // The 5x5 pen (11..15, 14..18) and the path loop around it (10..16, 13..19); every inner
        // loop tile is a view edge. Animals stand on the pen's middle row, west to east.
        constexpr TileCoordsXY kPenMin{ 11, 14 };
        constexpr TileCoordsXY kPenMax{ 15, 18 };
        constexpr int32_t kAnimalRow = 16;
        // The zoo's own fence: it carries its images, so it also draws under ZOO_NO_RCT2.
        constexpr std::string_view kM1FenceObject = "zoo.wall.fence_wood";

        /**
         * PLAN 7 step 13: a 32x32 flat park. Guests spawn at (1,16) outside the park, enter at
         * (3,16) and walk a stub to a path loop around one fenced 5x5 enclosure.
         */
        ScriptedParkResult BuildM1Park(GameState_t& gameState, IContext& context, const ScenarioOptions& options)
        {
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
                .fenceRect(kPenMin, kPenMax, kM1FenceObject);
            // Row by row from the middle row, wrapping round the pen (tiles may hold several animals).
            const auto penWidth = kPenMax.x - kPenMin.x + 1;
            const auto penHeight = kPenMax.y - kPenMin.y + 1;
            for (int32_t i = 0; i < static_cast<int32_t>(options.animals); i++)
            {
                const auto row = (kAnimalRow - kPenMin.y + i / penWidth) % penHeight;
                builder.animal({ kPenMin.x + i % penWidth, kPenMin.y + row });
            }
            for (uint32_t i = 0; i < options.keepers; i++)
                builder.zookeeper();
            return builder.entranceFee(options.entranceFee).openPark().finish();
        }

        constexpr std::array kScenarios{
            ScriptedScenario{ "m1-capybara", "32x32 loop park, one 5x5 pen with 3 capybaras, 1 zookeeper, free entry",
                              { kM1Animals, kM1Keepers, kM1EntranceFee }, BuildM1Park },
            ScriptedScenario{ "m1-control", "m1-capybara without the animals (the happiness baseline)",
                              { 0, kM1Keepers, kM1EntranceFee }, BuildM1Park },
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
