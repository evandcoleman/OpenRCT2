/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M23 step 4 (D-3314): an animal's daily encounter count and stress in the running sim. Named ZooWelfare* so the
// welfare filter runs it with the rest.

#include "ZooTestFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/zoo/encounter/EncounterRules.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/welfare/Welfare.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooWelfareStress : public ZooTestFixture
{
protected:
    // A needs update runs once every 128 ticks, staggered by id.
    static constexpr uint32_t kNeedsPeriod = 128;

    Animal& build()
    {
        const auto* scenario = FindScriptedScenario("m1-capybara");
        EXPECT_NE(scenario, nullptr);
        seed();
        const auto built = scenario->build(gameState(), *context, scenario->defaults);
        EXPECT_TRUE(built.success) << built.error;
        tick(1);
        return **EntityList<Animal>().begin();
    }

    // Ticks until the animal's welfare changes (its needs update) and returns the welfare it was given.
    static uint8_t WelfareAfterNextNeedsUpdate(ZooWelfareStress& test, EntityId id)
    {
        auto* animal = test.gameState().entities.getEntity<Animal>(id);
        const auto before = animal->welfare;
        for (uint32_t i = 0; i <= kNeedsPeriod; i++)
        {
            test.tick(1);
            animal = test.gameState().entities.getEntity<Animal>(id);
            if (animal->welfare != before)
                break;
        }
        return animal->welfare;
    }
};

TEST_F(ZooWelfareStress, StressLowersAnAnimalsWelfareByExactlyItsAmount)
{
    auto& animal = build();
    const auto id = animal.id;
    animal.welfare = 0; // so the update is visible
    animal.stress = kMaxStress;

    const auto shown = WelfareAfterNextNeedsUpdate(*this, id);

    const auto* now = gameState().entities.getEntity<Animal>(id);
    const auto unstressed = ComputeWelfare(now->needs()).welfare;
    ASSERT_GT(unstressed, kMaxStress) << "a well-kept capybara";
    EXPECT_EQ(shown, unstressed - std::min<int>(kMaxStress, unstressed));
    EXPECT_LE(shown, ComputeWelfare(now->needs()).cap) << "inside the D-1001 cap";
}

TEST_F(ZooWelfareStress, NoStressLeavesWelfareAsTheNeedsGiveIt)
{
    auto& animal = build();
    const auto id = animal.id;
    animal.welfare = 0;

    const auto shown = WelfareAfterNextNeedsUpdate(*this, id);

    EXPECT_EQ(shown, ComputeWelfare(gameState().entities.getEntity<Animal>(id)->needs()).welfare);
}

TEST_F(ZooWelfareStress, TheDayPassAdvancesStressAndResetsTheCount)
{
    auto& animal = build();
    const auto id = animal.id;
    const auto allowance = 6; // the capybara's dailyPerAnimal (D-3304)
    animal.encountersToday = allowance + 3;
    animal.stress = 0;

    tickDays(1);

    auto* after = gameState().entities.getEntity<Animal>(id);
    EXPECT_EQ(after->stress, NextStress(0, allowance + 3, allowance)) << "one day pass: 0 - 8 + 8 x 3";
    EXPECT_EQ(after->encountersToday, 0);
    const auto afterOneDay = after->stress;

    tickDays(1);
    EXPECT_EQ(gameState().entities.getEntity<Animal>(id)->stress, NextStress(afterOneDay, 0, allowance)) << "recovers by 8";
}
