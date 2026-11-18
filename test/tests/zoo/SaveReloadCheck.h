/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/zoo/ZooState.h>
#include <vector>

namespace OpenRCT2::ZooTest
{
    // What a tick leaves behind that a save round trip must reproduce: every entity, the RNG and the zoo's totals.
    struct ParkSample
    {
        std::array<std::byte, 20> checksum{};
        uint32_t random{};
        Zoo::CareTotals care;
        bool operator==(const ParkSample&) const = default;
    };

    inline ParkSample SamplePark(GameState_t& gameState)
    {
        ParkSample sample;
        const auto raw = gameState.entities.getAllEntitiesChecksum().raw;
        std::copy_n(raw.begin(), sample.checksum.size(), sample.checksum.begin());
        sample.random = ScenarioRandState().s0;
        sample.care = Zoo::GetZooState(gameState).careTotals;
        return sample;
    }

    /**
     * C1 (M11): saves the park now, runs `ticks` ticks, reloads the save and runs them again; every tick must match
     * the unbroken run. The context's modules keep their run settings across the load, as a game's do.
     */
    inline void ExpectReloadMatchesUnbroken(IContext& context, uint32_t ticks)
    {
        MemoryStream saved;
        ParkFileExporter().Export(getGameState(), saved, kParkFileNetCompressionLevel);
        saved.SetPosition(0);

        std::vector<ParkSample> straight;
        for (uint32_t t = 0; t < ticks; t++)
        {
            gameStateUpdateLogic();
            straight.push_back(SamplePark(getGameState()));
        }
        ASSERT_TRUE(context.LoadParkFromStream(&saved, ""));
        for (uint32_t t = 0; t < ticks; t++)
        {
            gameStateUpdateLogic();
            ASSERT_EQ(SamplePark(getGameState()), straight[t]) << "tick " << t;
        }
    }
} // namespace OpenRCT2::ZooTest
