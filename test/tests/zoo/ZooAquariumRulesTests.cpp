/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <array>
#include <gtest/gtest.h>
#include <openrct2/zoo/aquarium/AquariumRules.h>

using namespace OpenRCT2::Zoo;

namespace
{
    // D-3405's four species as the rules see them.
    DisplaySpeciesTraits Clownfish()
    {
        return { .kinds = DisplayKindBit(DisplayKind::reef),
                 .size = 2,
                 .temperature = TemperatureBit(WaterTemperature::tropical),
                 .groupMin = 2 };
    }
    DisplaySpeciesTraits MoonJelly()
    {
        return { .kinds = DisplayKindBit(DisplayKind::jellyfish),
                 .size = 2,
                 .temperature = static_cast<TemperatureBands>(
                     TemperatureBit(WaterTemperature::temperate) | TemperatureBit(WaterTemperature::cold)),
                 .groupMin = 4 };
    }
    DisplaySpeciesTraits Octopus()
    {
        return { .kinds = DisplayKindBit(DisplayKind::octopusDen),
                 .size = 4,
                 .temperature = TemperatureBit(WaterTemperature::cold),
                 .groupMin = 1,
                 .maxPerDisplay = 1,
                 .escapeArtist = true };
    }
    DisplaySpeciesTraits Shark()
    {
        return { .kinds = DisplayKindBit(DisplayKind::sharkTunnel),
                 .size = 10,
                 .temperature = TemperatureBit(WaterTemperature::tropical),
                 .groupMin = 1 };
    }
} // namespace

TEST(ZooAquariumRules, TankTableMatchesTheDecision)
{
    // D-3404, money in tenths of a pound.
    const auto& reef = GetTankSpec(DisplayKind::reef);
    EXPECT_EQ(reef.cost, 20000);
    EXPECT_EQ(reef.capacity, 24);
    EXPECT_EQ(reef.temperature, WaterTemperature::tropical);
    EXPECT_EQ(reef.serviceCost, 200);
    const auto& jelly = GetTankSpec(DisplayKind::jellyfish);
    EXPECT_EQ(jelly.cost, 25000);
    EXPECT_EQ(jelly.capacity, 24);
    EXPECT_EQ(jelly.temperature, WaterTemperature::temperate);
    EXPECT_EQ(jelly.serviceCost, 100);
    const auto& shark = GetTankSpec(DisplayKind::sharkTunnel);
    EXPECT_EQ(shark.cost, 120000);
    EXPECT_EQ(shark.capacity, 40);
    EXPECT_EQ(shark.temperature, WaterTemperature::tropical);
    EXPECT_EQ(shark.serviceCost, 600);
    const auto& den = GetTankSpec(DisplayKind::octopusDen);
    EXPECT_EQ(den.cost, 30000);
    EXPECT_EQ(den.capacity, 4);
    EXPECT_EQ(den.temperature, WaterTemperature::cold);
    EXPECT_EQ(den.serviceCost, 150);
}

TEST(ZooAquariumRules, NamesRoundTrip)
{
    for (uint8_t i = 0; i < kDisplayKindCount; i++)
    {
        const auto kind = static_cast<DisplayKind>(i);
        EXPECT_EQ(DisplayKindFromName(DisplayKindName(kind)), kind);
    }
    EXPECT_EQ(DisplayKindName(DisplayKind::sharkTunnel), "shark_tunnel");
    EXPECT_FALSE(DisplayKindFromName("pond").has_value());
    EXPECT_EQ(WaterTemperatureFromName("cold"), WaterTemperature::cold);
    EXPECT_FALSE(WaterTemperatureFromName("lukewarm").has_value());
}

TEST(ZooAquariumRules, StockingAcceptsTheRightTankUpToCapacity)
{
    // A reef holds 24 load units; a clownfish is 2, so 12 fit and the 13th does not.
    EXPECT_EQ(CanStock(DisplayKind::reef, 0, 0, Clownfish(), 12), StockRefusal::none);
    EXPECT_EQ(CanStock(DisplayKind::reef, 22, 11, Clownfish(), 1), StockRefusal::none);
    EXPECT_EQ(CanStock(DisplayKind::reef, 24, 12, Clownfish(), 1), StockRefusal::tankFull);
    EXPECT_EQ(CanStock(DisplayKind::reef, 0, 0, Clownfish(), 13), StockRefusal::tankFull);
    // A shark is 10 in a 40 tunnel.
    EXPECT_EQ(CanStock(DisplayKind::sharkTunnel, 30, 3, Shark(), 1), StockRefusal::none);
    EXPECT_EQ(CanStock(DisplayKind::sharkTunnel, 31, 3, Shark(), 1), StockRefusal::tankFull);
}

TEST(ZooAquariumRules, EachWrongTankHasItsOwnReason)
{
    EXPECT_EQ(CanStock(DisplayKind::jellyfish, 0, 0, Clownfish(), 1), StockRefusal::wrongKind);
    EXPECT_EQ(CanStock(DisplayKind::reef, 0, 0, Shark(), 1), StockRefusal::wrongKind) << "the shark needs the tunnel";

    // A species that lists the kind but not its water: clownfish data that also claims the jellyfish tank.
    auto confused = Clownfish();
    confused.kinds |= DisplayKindBit(DisplayKind::jellyfish);
    EXPECT_EQ(CanStock(DisplayKind::jellyfish, 0, 0, confused, 1), StockRefusal::wrongTemperature);

    // The den holds 4 load units, exactly one octopus; a second is refused for the species' limit before capacity.
    EXPECT_EQ(CanStock(DisplayKind::octopusDen, 0, 0, Octopus(), 1), StockRefusal::none);
    EXPECT_EQ(CanStock(DisplayKind::octopusDen, 4, 1, Octopus(), 1), StockRefusal::tooManyOfSpecies);
    EXPECT_EQ(CanStock(DisplayKind::octopusDen, 0, 0, Octopus(), 2), StockRefusal::tooManyOfSpecies);
    EXPECT_EQ(CanStock(DisplayKind::jellyfish, 0, 0, MoonJelly(), 4), StockRefusal::none);
    EXPECT_EQ(CanStock(DisplayKind::reef, 0, 0, MoonJelly(), 1), StockRefusal::wrongKind);
}

TEST(ZooAquariumRules, WaterDecaysByBaseAndLoad)
{
    // Empty tanks lose their base rate; a full one 16 more; the den is flat.
    EXPECT_EQ(DailyWaterDecay(DisplayKind::reef, 0), 8);
    EXPECT_EQ(DailyWaterDecay(DisplayKind::reef, 24), 24);
    EXPECT_EQ(DailyWaterDecay(DisplayKind::reef, 12), 16);
    EXPECT_EQ(DailyWaterDecay(DisplayKind::reef, 23), 8 + 16 * 23 / 24);
    EXPECT_EQ(DailyWaterDecay(DisplayKind::jellyfish, 0), 6);
    EXPECT_EQ(DailyWaterDecay(DisplayKind::jellyfish, 24), 22);
    EXPECT_EQ(DailyWaterDecay(DisplayKind::sharkTunnel, 0), 10);
    EXPECT_EQ(DailyWaterDecay(DisplayKind::sharkTunnel, 40), 26);
    EXPECT_EQ(DailyWaterDecay(DisplayKind::octopusDen, 0), 6);
    EXPECT_EQ(DailyWaterDecay(DisplayKind::octopusDen, 4), 6);
    // Overstocked data (a load past capacity) never decays faster than a full tank.
    EXPECT_EQ(DailyWaterDecay(DisplayKind::reef, 1000), 24);

    EXPECT_EQ(DailyFoodDecay(0), 0u);
    EXPECT_EQ(DailyFoodDecay(24), 48u);
    EXPECT_EQ(Decayed(10, 11), 0);
    EXPECT_EQ(Decayed(255, 16), 239);
    EXPECT_EQ(Decayed(255, 100000), 0);
}

TEST(ZooAquariumRules, TankNeedsFollowWaterFoodAndGroup)
{
    const auto fresh = TankNeeds({}, true, 4, 4);
    EXPECT_EQ(fresh.food, 255);
    EXPECT_EQ(fresh.water, 255);
    EXPECT_EQ(fresh.habitat, 255);
    EXPECT_EQ(fresh.social, 255);
    EXPECT_EQ(fresh.space, 255);
    EXPECT_EQ(fresh.enrichment, kTankEnrichment);
    EXPECT_EQ(fresh.health, 255);

    // A lonely jelly: 1 of a group of 4 is a quarter of 255.
    EXPECT_EQ(TankNeeds({}, true, 1, 4).social, 255 / 4);
    // More than the group is still 255.
    EXPECT_EQ(TankNeeds({}, true, 9, 4).social, 255);
    EXPECT_EQ(TankNeeds({}, false, 4, 4).habitat, 0);

    // Water at the boundary keeps health; one below starts to cost it (x4).
    EXPECT_EQ(TankNeeds({ .water = 64, .food = 200 }, true, 2, 2).health, 255);
    EXPECT_EQ(TankNeeds({ .water = 63, .food = 200 }, true, 2, 2).health, 252);
    EXPECT_EQ(TankNeeds({ .water = 10, .food = 200 }, true, 2, 2).health, 40);
    EXPECT_EQ(TankNeeds({ .water = 10, .food = 200 }, true, 2, 2).food, 200);
}

TEST(ZooAquariumRules, NeglectedWaterLowersWelfareWithinTheCap)
{
    const auto clean = ComputeWelfare(TankNeeds({}, true, 2, 2));
    const auto murky = ComputeWelfare(TankNeeds({ .water = 40, .food = 255 }, true, 2, 2));
    EXPECT_GT(clean.welfare, 200);
    EXPECT_LT(murky.welfare, clean.welfare);
    // D-1001: never above the worst need plus the allowance.
    for (uint8_t water : { 0, 20, 63, 64, 128, 255 })
    {
        for (uint8_t food : { 0, 100, 255 })
        {
            const auto needs = TankNeeds({ .water = water, .food = food }, true, 1, 4);
            const auto result = ComputeWelfare(needs);
            EXPECT_LE(result.welfare, result.cap);
            EXPECT_LE(static_cast<int32_t>(result.welfare), std::min<int32_t>(water, food) + kWorstNeedAllowance);
        }
    }
}

TEST(ZooAquariumRules, VisitLengthClampsAtBothEnds)
{
    EXPECT_EQ(VisitTicks(0, 0), 384);
    EXPECT_EQ(VisitTicks(1, 1), 384 + 128 + 96);
    EXPECT_EQ(VisitTicks(4, 4), 384 + 512 + 384);
    EXPECT_EQ(VisitTicks(6, 3), 1440) << "384 + 768 + 288 is under the cap";
    EXPECT_EQ(VisitTicks(6, 4), 1536);
    EXPECT_EQ(VisitTicks(6, 100), 1536);
    EXPECT_EQ(VisitTicks(1000, 1000), 1536);
}

TEST(ZooAquariumRules, VisitSatisfactionIsTheGlassMeanPlusVariety)
{
    EXPECT_EQ(VisitSatisfaction({}, 0), 0);
    const std::array<int16_t, 2> two{ 20, 40 };
    // mean 30, x125/100 = 37, + 2 x 2 species.
    EXPECT_EQ(VisitSatisfaction(two, 2), 37 + 4);
    const std::array<int16_t, 1> sad{ -20 };
    EXPECT_EQ(VisitSatisfaction(sad, 1), -25 + 2);
}

TEST(ZooAquariumRules, ExcitementRisesWithTanksSpeciesAndTheShark)
{
    // Welfare 192 is the neutral factor.
    EXPECT_EQ(Excitement(0, 0, false, 192), 150);
    EXPECT_EQ(Excitement(1, 1, false, 192), 250);
    EXPECT_EQ(Excitement(2, 2, true, 192), 150 + 120 + 80 + 80);
    EXPECT_LT(Excitement(1, 1, false, 192), Excitement(2, 1, false, 192));
    EXPECT_LT(Excitement(2, 1, false, 192), Excitement(2, 2, false, 192));
    // Welfare clamps at 96 and 230.
    EXPECT_EQ(Excitement(1, 1, false, 0), 250 * 96 / 192);
    EXPECT_EQ(Excitement(1, 1, false, 95), 250 * 96 / 192);
    EXPECT_EQ(Excitement(1, 1, false, 255), 250 * 230 / 192);
    EXPECT_LT(Excitement(3, 2, false, 120), Excitement(3, 2, false, 200)) << "neglect lowers the rating";
}

TEST(ZooAquariumRules, OctopusEscapesOnlyFromAnEmptyDenSecurity)
{
    EXPECT_FALSE(OctopusEscapes(1, true));
    EXPECT_TRUE(OctopusEscapes(0, true));
    EXPECT_FALSE(OctopusEscapes(0, false));
    // From full, the 16th day's decay reaches 0.
    uint8_t security = kTankFull;
    int days = 0;
    while (!OctopusEscapes(security, true))
    {
        security = Decayed(security, kDenSecurityDecayPerDay);
        days++;
    }
    EXPECT_EQ(days, 16);
}
