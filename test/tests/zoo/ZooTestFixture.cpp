/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTestFixture.h"

#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/zoo/entity/Dung.h>

#include <vector>

namespace OpenRCT2::ZooTest
{
    void ZooTestFixture::SetUp()
    {
        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;
        context = CreateContext();
        ASSERT_TRUE(context->Initialise());
    }

    void ZooTestFixture::TearDown()
    {
        context.reset();
    }

    GameState_t& ZooTestFixture::gameState()
    {
        return getGameState();
    }

    namespace
    {
        // splitmix64: spreads small consecutive seeds over the whole state space.
        uint32_t SplitMix(uint64_t value)
        {
            value += 0x9E3779B97F4A7C15ull;
            value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
            value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
            return static_cast<uint32_t>(value ^ (value >> 31));
        }
    } // namespace

    void ZooTestFixture::seed(uint32_t seed)
    {
        ScenarioRandSeed(SplitMix(seed), SplitMix(uint64_t{ seed } + 1));
    }

    void ZooTestFixture::tick(uint32_t ticks)
    {
        for (uint32_t i = 0; i < ticks; i++)
            gameStateUpdateLogic();
    }

    void ZooTestFixture::tickWithoutDung(uint32_t ticks)
    {
        for (uint32_t i = 0; i < ticks; i++)
        {
            gameStateUpdateLogic();
            clearDung();
        }
    }

    void ZooTestFixture::clearDung()
    {
        std::vector<Zoo::Dung*> piles;
        for (auto* dung : EntityList<Zoo::Dung>())
            piles.push_back(dung);
        for (auto* dung : piles)
            dung->remove(getGameState());
    }

    uint32_t ZooTestFixture::tickDays(uint32_t days)
    {
        // A day lasts roughly 528-546 ticks; the cap only guards against a stalled date.
        constexpr uint32_t kMaxTicksPerDay = 1024;
        uint32_t ticks = 0;
        for (uint32_t transitions = 0; transitions < days; transitions++)
        {
            const auto startDay = gameState().date.GetDay();
            const auto startMonth = gameState().date.GetMonthsElapsed();
            uint32_t ticksThisDay = 0;
            while (gameState().date.GetDay() == startDay && gameState().date.GetMonthsElapsed() == startMonth)
            {
                gameStateUpdateLogic();
                ticks++;
                if (++ticksThisDay > kMaxTicksPerDay)
                {
                    ADD_FAILURE() << "date did not advance";
                    return ticks;
                }
            }
        }
        return ticks;
    }

    size_t ZooTestFixture::countPathTiles()
    {
        size_t count = 0;
        const auto size = gameState().mapSize;
        for (int32_t y = 0; y < size.y; y++)
        {
            for (int32_t x = 0; x < size.x; x++)
            {
                for (auto* el : TileElementsView<PathElement>(TileCoordsXY{ x, y }))
                {
                    if (el != nullptr)
                    {
                        count++;
                        break;
                    }
                }
            }
        }
        return count;
    }
} // namespace OpenRCT2::ZooTest
