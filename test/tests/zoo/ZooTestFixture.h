/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/world/Location.hpp>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::ZooTest
{
    constexpr uint32_t kDefaultSeed = 1;

    /**
     * Headless, no-graphics context for zoo tests (the same set-up PlayTests uses).
     * Each test gets a fresh context; the game state is a process-wide global, so
     * builders always start from gameStateInitAll.
     */
    class ZooTestFixture : public testing::Test
    {
    protected:
        std::unique_ptr<IContext> context;

        void SetUp() override;
        void TearDown() override;

        GameState_t& gameState();

        // Seeds ScenarioRand so a test run is reproducible regardless of what ran before.
        void seed(uint32_t seed = kDefaultSeed);

        void tick(uint32_t ticks);
        // Ticks with every dung pile removed after each tick: for tests of needs or viewing that
        // must not depend on how dirty their gateless pens get (D-1408).
        void tickWithoutDung(uint32_t ticks);
        void clearDung();

        // Ticks until `days` day-boundary transitions have happened; returns the ticks run.
        uint32_t tickDays(uint32_t days);

        size_t countPathTiles();
    };
} // namespace OpenRCT2::ZooTest
