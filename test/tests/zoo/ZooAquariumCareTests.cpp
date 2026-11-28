/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 (D-3407, D-3408): at each day start an aquarium's tanks lose water quality and food by their load, octopus dens
// lose security, and an octopus whose den security has run out escapes, once, with a news item.

#include "ZooAquariumFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumCare.h>
#include <openrct2/zoo/aquarium/AquariumRide.h>
#include <openrct2/zoo/aquarium/AquariumRules.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    constexpr std::string_view kOctopus = "zoo.animal.giant_pacific_octopus";
} // namespace

class ZooAquariumCare : public ZooAquariumFixture
{
protected:
    TankSpeciesLookup tankSpecies()
    {
        auto& objects = context->GetObjectManager();
        return TankSpeciesFrom([&objects](ObjectEntryIndex index) { return objects.GetLoadedObject<AnimalObject>(index); });
    }

    size_t escapeNews()
    {
        return std::ranges::count_if(gameState().park.newsItems.queue, [](const auto& item) {
            return !item.isEmpty() && item.text.find("escaped from") != std::string::npos;
        });
    }
};

TEST_F(ZooAquariumCare, AnUnservicedReefFoulsOnThePredictedDayAndWelfareFalls)
{
    build();
    ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
    const auto& tank = [this]() -> const AquariumTank& { return record()->tanks.front(); };
    const auto load = TankLoad(tank(), tankSpecies());
    ASSERT_EQ(load, 12u); // six clownfish of size 2
    const auto decay = DailyWaterDecay(DisplayKind::reef, load);
    ASSERT_EQ(decay, 16); // 8 + 16 x 12 / 24
    const auto welfareBefore = TankWelfare(tank(), tankSpecies());
    ASSERT_TRUE(welfareBefore.has_value());

    // 255 - 16 x 7 = 143 is still clean; the eighth day takes it to 127.
    tickDays(7);
    EXPECT_EQ(tank().water, 143);
    EXPECT_EQ(tank().food, 255 - 7 * DailyFoodDecay(load));
    tickDays(1);
    EXPECT_EQ(tank().water, 127);
    EXPECT_LT(tank().water, 128);

    const auto welfareAfter = TankWelfare(tank(), tankSpecies());
    ASSERT_TRUE(welfareAfter.has_value());
    EXPECT_LT(*welfareAfter, *welfareBefore);
    EXPECT_EQ(countIn(0, kClownfish), 6u) << "nothing dies in M24";
}

TEST_F(ZooAquariumCare, AnOctopusEscapesOnceOnThePredictedDayWithNews)
{
    build();
    ASSERT_EQ(addTank(DisplayKind::octopusDen).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kOctopus, 1).error, GameActions::Status::ok);
    const auto removedBefore = GetZooState(gameState()).careTotals.escapeesRemoved;

    // Den security falls 16 a day from 255: day 15 leaves 15, day 16 reaches 0 and the octopus is out.
    tickDays(15);
    EXPECT_EQ(record()->tanks.front().denSecurity, 15);
    EXPECT_EQ(countIn(0, kOctopus), 1u);
    EXPECT_EQ(escapeNews(), 0u);

    tickDays(1);
    EXPECT_EQ(record()->tanks.front().denSecurity, 0);
    EXPECT_EQ(countIn(0, kOctopus), 0u);
    EXPECT_EQ(record()->totals.escapes, 1u);
    EXPECT_EQ(GetZooState(gameState()).careTotals.escapeesRemoved, removedBefore + 1);
    EXPECT_EQ(escapeNews(), 1u);

    // The news item leaves the recent queue as it ages, so the totals are what show there was no second escape.
    tickDays(3);
    EXPECT_EQ(record()->totals.escapes, 1u) << "an empty den has nothing left to escape";
    EXPECT_EQ(GetZooState(gameState()).careTotals.escapeesRemoved, removedBefore + 1);
}

TEST(ZooAquariumCareDay, AnEmptyTankLosesOnlyItsBaseWaterRate)
{
    AquariumState state;
    state = WithTankAdded(std::move(state), RideId::FromUnderlying(3), DisplayKind::jellyfish);
    const auto none = [](ObjectEntryIndex) -> const DisplaySpeciesTraits* { return nullptr; };

    const auto day = AdvanceAquariumDay(state, none);

    const auto& tank = day.state.find(RideId::FromUnderlying(3))->tanks.front();
    EXPECT_EQ(tank.water, kTankFull - GetTankSpec(DisplayKind::jellyfish).baseWaterDecay);
    EXPECT_EQ(tank.food, kTankFull);
    EXPECT_EQ(tank.denSecurity, kTankFull) << "only a den loses security";
    EXPECT_TRUE(day.escapes.empty());
    EXPECT_FALSE(TankWelfare(tank, none).has_value()) << "an empty tank has no welfare";
}
