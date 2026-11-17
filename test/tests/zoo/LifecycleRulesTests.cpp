/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <algorithm>
#include <gtest/gtest.h>
#include <map>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/welfare/Welfare.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;

namespace
{
    // The capybara's committed block (data/zoo/objects/zoo.animal.capybara).
    LifecycleParams Capybara()
    {
        LifecycleParams p;
        p.maturityDays = 90;
        p.lifespanDays = 500;
        p.elderPercent = 20;
        p.gestationDays = 30;
        p.litterMin = 1;
        p.litterMax = 3;
        p.breedingIntervalDays = 60;
        p.conceptionChance = 32;
        p.minBreedingWelfare = 160;
        return p;
    }

    // xorshift32: a fixed, seedable stand-in for ScenarioRand.
    LifecycleRng SeededRng(uint32_t seed)
    {
        auto state = std::make_shared<uint32_t>(seed == 0 ? 1u : seed);
        return [state](uint32_t max) -> uint32_t {
            auto& s = *state;
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            return max == 0 ? 0 : s % max;
        };
    }

    LifeRecord Adult(EnclosureId pen, AnimalSex sex, const LifecycleParams& p)
    {
        LifeRecord r;
        r.pen = pen;
        r.species = 0;
        r.sex = sex;
        r.ageDays = p.maturityDays;
        r.lifespanDays = p.lifespanDays;
        r.welfare = 255;
        return r;
    }

    ConceptionInputs EligibleFemale()
    {
        ConceptionInputs in;
        in.stage = LifeStage::adult;
        in.sex = AnimalSex::female;
        in.welfare = 255;
        in.housed = true;
        in.breedingAllowed = true;
        in.adultMaleInPen = true;
        in.penHeadcount = 2;
        in.reservedYoung = 0;
        in.capacity = 9;
        return in;
    }

    const EnclosureId kPen = EnclosureId::FromUnderlying(1);

    PopulationCounts Counts(uint32_t parkAnimals)
    {
        PopulationCounts counts;
        counts.parkAnimals = parkAnimals;
        counts.freeEntities = 10000;
        return counts;
    }
} // namespace

TEST(ZooLifecycleRules, StageFromAge)
{
    const auto p = Capybara();
    EXPECT_EQ(StageFor(p, 0, 500), LifeStage::juvenile);
    EXPECT_EQ(StageFor(p, 89, 500), LifeStage::juvenile);
    EXPECT_EQ(StageFor(p, 90, 500), LifeStage::adult);
    // The last fifth of its own lifespan: 500 - 100.
    EXPECT_EQ(ElderAge(p, 500), 400);
    EXPECT_EQ(StageFor(p, 399, 500), LifeStage::adult);
    EXPECT_EQ(StageFor(p, 400, 500), LifeStage::elder);
    // A short-lived individual still matures before it is old.
    EXPECT_EQ(StageFor(p, 95, 100), LifeStage::elder);
    EXPECT_EQ(StageFor(p, 89, 100), LifeStage::juvenile);
}

TEST(ZooLifecycleRules, PenCapacityMatchesSpaceTarget)
{
    for (uint32_t tiles = 1; tiles <= 64; tiles++)
    {
        for (uint8_t space = 1; space <= 8; space++)
        {
            const auto capacity = PenCapacity(tiles, space);
            if (capacity > 0)
                EXPECT_EQ(SpaceTarget(tiles, capacity, space), 255) << tiles << " tiles, " << int{ space };
            EXPECT_LT(SpaceTarget(tiles, capacity + 1, space), 255) << tiles << " tiles, " << int{ space };
        }
        // No space need: one animal per tile.
        EXPECT_EQ(PenCapacity(tiles, 0), tiles);
    }
}

TEST(ZooLifecycleRules, ConceiveNeedsAdultMaleSameSpeciesWelfareRoom)
{
    const auto p = Capybara();
    EXPECT_TRUE(CanConceive(p, EligibleFemale()));

    auto in = EligibleFemale();
    in.sex = AnimalSex::male;
    EXPECT_FALSE(CanConceive(p, in));
    in = EligibleFemale();
    in.stage = LifeStage::juvenile;
    EXPECT_FALSE(CanConceive(p, in));
    in = EligibleFemale();
    in.stage = LifeStage::elder;
    EXPECT_FALSE(CanConceive(p, in));
    in = EligibleFemale();
    in.adultMaleInPen = false;
    EXPECT_FALSE(CanConceive(p, in));
    in = EligibleFemale();
    in.welfare = p.minBreedingWelfare - 1;
    EXPECT_FALSE(CanConceive(p, in));
    in.welfare = p.minBreedingWelfare;
    EXPECT_TRUE(CanConceive(p, in));
    in = EligibleFemale();
    in.housed = false;
    EXPECT_FALSE(CanConceive(p, in));
    in = EligibleFemale();
    in.breedingAllowed = false;
    EXPECT_FALSE(CanConceive(p, in));
    in = EligibleFemale();
    in.pregnant = true;
    EXPECT_FALSE(CanConceive(p, in));
    in = EligibleFemale();
    in.cooldownDays = 1;
    EXPECT_FALSE(CanConceive(p, in));

    // Room for the largest litter: 6 + 0 + 3 = 9 fits, 7 + 0 + 3 does not, nor does 6 + 1 reserved + 3.
    in = EligibleFemale();
    in.penHeadcount = 6;
    EXPECT_TRUE(CanConceive(p, in));
    in.penHeadcount = 7;
    EXPECT_FALSE(CanConceive(p, in));
    in.penHeadcount = 6;
    in.reservedYoung = 1;
    EXPECT_FALSE(CanConceive(p, in));
}

TEST(ZooLifecycleRules, LitterClampedToCapacityAndEntityReserve)
{
    BirthRoom room;
    room.penHeadcount = 7;
    room.capacity = 9;
    room.parkAnimals = 7;
    room.freeEntities = 5000;
    room.limits = PopulationLimits{};
    EXPECT_EQ(ClampLitter(3, room), 2);
    room.penHeadcount = 9;
    EXPECT_EQ(ClampLitter(3, room), 0);
    room.penHeadcount = 12; // already over (the player placed more): no births
    EXPECT_EQ(ClampLitter(3, room), 0);

    room.penHeadcount = 2;
    room.parkAnimals = 11;
    room.limits.maxAnimals = 12;
    EXPECT_EQ(ClampLitter(3, room), 1);
    room.parkAnimals = 12;
    EXPECT_EQ(ClampLitter(3, room), 0);

    room.parkAnimals = 2;
    room.limits = PopulationLimits{};
    room.freeEntities = room.limits.minFreeEntities + 2;
    EXPECT_EQ(ClampLitter(3, room), 2);
    room.freeEntities = room.limits.minFreeEntities - 1;
    EXPECT_EQ(ClampLitter(3, room), 0);
}

TEST(ZooLifecycleRules, SaleValueByStageAndWelfare)
{
    const money64 price = 4000;
    // Adults fetch most, juveniles less, elders least; poor welfare halves the price at worst.
    EXPECT_EQ(SaleValue(price, LifeStage::adult, 255), 3000);
    EXPECT_EQ(SaleValue(price, LifeStage::juvenile, 255), 2000);
    EXPECT_EQ(SaleValue(price, LifeStage::elder, 255), 1000);
    EXPECT_EQ(SaleValue(price, LifeStage::adult, 0), 1500);
    EXPECT_LT(SaleValue(price, LifeStage::adult, 128), SaleValue(price, LifeStage::adult, 255));
    EXPECT_GT(SaleValue(price, LifeStage::adult, 128), SaleValue(price, LifeStage::adult, 0));
    EXPECT_EQ(SaleValue(0, LifeStage::adult, 255), 0);
}

TEST(ZooLifecycleRules, PlacementIsDeterministicMinoritySex)
{
    EXPECT_EQ(PlacementSex(0, 0), AnimalSex::female);
    EXPECT_EQ(PlacementSex(1, 0), AnimalSex::male);
    EXPECT_EQ(PlacementSex(1, 1), AnimalSex::female);
    EXPECT_EQ(PlacementSex(1, 2), AnimalSex::female);
    EXPECT_EQ(PlacementSex(3, 2), AnimalSex::male);

    const auto p = Capybara();
    for (uint32_t id = 0; id < 200; id++)
    {
        const auto lifespan = PlacedLifespan(p, id);
        EXPECT_GE(lifespan, 450);
        EXPECT_LE(lifespan, 550);
        EXPECT_EQ(lifespan, PlacedLifespan(p, id));
    }
    EXPECT_NE(PlacedLifespan(p, 1), PlacedLifespan(p, 2));
}

TEST(ZooLifecycleRules, PureTrajectoryBoundedThreeYears)
{
    const auto p = Capybara();
    constexpr uint32_t kTiles = 36; // 6x6
    constexpr uint8_t kSpace = 4;
    const auto capacity = PenCapacity(kTiles, kSpace);
    ASSERT_EQ(capacity, 9u);
    const SpeciesLifeLookup lookup = [&p](ObjectEntryIndex) { return SpeciesLife{ &p, kSpace }; };
    const std::vector<PenFacts> pens = { { kPen, kTiles, true } };

    for (uint32_t seed = 1; seed <= 3; seed++)
    {
        const auto rng = SeededRng(seed);
        std::vector<LifeRecord> animals = { Adult(kPen, AnimalSex::male, p), Adult(kPen, AnimalSex::female, p) };
        uint32_t births = 0;
        uint32_t deaths = 0;
        uint32_t firstBirthDay = 0;
        for (uint32_t day = 1; day <= 735; day++)
        {
            const auto before = static_cast<uint32_t>(animals.size());
            PopulationCounts counts;
            counts.parkAnimals = before;
            counts.freeEntities = 10000;
            const auto outcome = AdvanceLifecycleDay(animals, pens, lookup, counts, rng);
            ASSERT_EQ(outcome.records.size(), animals.size());

            std::vector<LifeRecord> next;
            for (size_t i = 0; i < outcome.records.size(); i++)
            {
                if (std::binary_search(outcome.deaths.begin(), outcome.deaths.end(), i))
                {
                    EXPECT_EQ(outcome.records[i].ageDays, outcome.records[i].lifespanDays);
                    deaths++;
                    continue;
                }
                next.push_back(outcome.records[i]);
            }
            for (const auto& birth : outcome.births)
            {
                for (const auto& young : birth.young)
                {
                    EXPECT_EQ(young.ageDays, 0);
                    EXPECT_EQ(young.pen, kPen);
                    next.push_back(young);
                    births++;
                }
                if (firstBirthDay == 0)
                    firstBirthDay = day;
            }
            animals = std::move(next);
            ASSERT_LE(animals.size(), std::max(before, capacity)) << "seed " << seed << " day " << day;
        }
        EXPECT_GT(births, 0u) << "seed " << seed;
        EXPECT_GT(deaths, 0u) << "seed " << seed;
        EXPECT_GT(firstBirthDay, 0u);
        EXPECT_LE(firstBirthDay, 245u) << "seed " << seed;
        EXPECT_GE(animals.size(), 1u) << "seed " << seed;
    }
}

TEST(ZooLifecycleRules, SpeciesWithoutLifecycleDoesNotAge)
{
    const SpeciesLifeLookup lookup = [](ObjectEntryIndex) { return SpeciesLife{ nullptr, 4 }; };
    LifeRecord r;
    r.pen = kPen;
    r.ageDays = 10;
    r.lifespanDays = 11;
    const std::vector<LifeRecord> animals = { r };
    const std::vector<PenFacts> pens = { { kPen, 36, true } };
    const auto outcome = AdvanceLifecycleDay(animals, pens, lookup, PopulationCounts{}, SeededRng(1));
    EXPECT_EQ(outcome.records, animals);
    EXPECT_TRUE(outcome.deaths.empty());
}

TEST(ZooLifecycleRules, OnlyEligibleFemalesDrawRandomness)
{
    const auto p = Capybara();
    const SpeciesLifeLookup lookup = [&p](ObjectEntryIndex) { return SpeciesLife{ &p, 4 }; };
    const std::vector<PenFacts> pens = { { kPen, 36, true } };
    uint32_t draws = 0;
    const LifecycleRng counting = [&draws](uint32_t) {
        draws++;
        return 255u; // never conceives
    };
    // Two males and a juvenile female: nobody is eligible.
    auto juvenile = Adult(kPen, AnimalSex::female, p);
    juvenile.ageDays = 10;
    const std::vector<LifeRecord> none = { Adult(kPen, AnimalSex::male, p), Adult(kPen, AnimalSex::male, p), juvenile };
    [[maybe_unused]] const auto quiet = AdvanceLifecycleDay(none, pens, lookup, Counts(3), counting);
    EXPECT_EQ(draws, 0u);
    // One eligible female: one conception roll.
    const std::vector<LifeRecord> one = { Adult(kPen, AnimalSex::male, p), Adult(kPen, AnimalSex::female, p) };
    [[maybe_unused]] const auto rolled = AdvanceLifecycleDay(one, pens, lookup, Counts(2), counting);
    EXPECT_EQ(draws, 1u);
}

TEST(ZooLifecycleRules, PregnancyIsLostWithTheMother)
{
    const auto p = Capybara();
    const SpeciesLifeLookup lookup = [&p](ObjectEntryIndex) { return SpeciesLife{ &p, 4 }; };
    const std::vector<PenFacts> pens = { { kPen, 36, true } };
    auto mother = Adult(kPen, AnimalSex::female, p);
    mother.ageDays = 499;
    mother.lifespanDays = 500;
    mother.litter = 2;
    mother.pregnancyDays = p.gestationDays - 1;
    const std::vector<LifeRecord> animals = { Adult(kPen, AnimalSex::male, p), mother };
    const auto outcome = AdvanceLifecycleDay(animals, pens, lookup, Counts(2), SeededRng(1));
    EXPECT_EQ(outcome.deaths, (std::vector<size_t>{ 1 }));
    EXPECT_TRUE(outcome.births.empty());
}

TEST(ZooLifecycleRules, BirthsWaitWhileTheMotherIsUnhoused)
{
    const auto p = Capybara();
    const SpeciesLifeLookup lookup = [&p](ObjectEntryIndex) { return SpeciesLife{ &p, 4 }; };
    const std::vector<PenFacts> pens = { { kPen, 36, true } };
    auto mother = Adult(EnclosureId::GetNull(), AnimalSex::female, p);
    mother.litter = 2;
    mother.pregnancyDays = p.gestationDays - 1;
    const std::vector<LifeRecord> animals = { mother };
    const auto outcome = AdvanceLifecycleDay(animals, pens, lookup, Counts(1), SeededRng(1));
    EXPECT_TRUE(outcome.births.empty());
    EXPECT_EQ(outcome.records[0].litter, 2);
    EXPECT_EQ(outcome.records[0].pregnancyDays, p.gestationDays);
}
