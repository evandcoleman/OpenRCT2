/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The zoo awards update (D-3540..D-3549): each new award is granted by the real park state it reads and withheld when
// that state falls short. One fixture per award; the pure rules are in ZooAwardTests.cpp.

#include "ZooAquariumFixture.h"
#include "ZooAwardFixture.h"
#include "ZooEncounterFixture.h"
#include "ZooExhibitFixture.h"

#include <openrct2/entity/Guest.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumState.h>
#include <openrct2/zoo/encounter/EncounterRules.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;
using namespace OpenRCT2::Zoo::ZooAwardThreshold;

// ---- best breeding programme ----

class ZooAwardBreeding : public ZooAwards
{
protected:
    // `perSpecies` newborns of each named species, from a mother in the pen.
    void bearYoung(uint32_t perSpecies, std::initializer_list<std::string_view> species = { kCapybara, kMeerkat })
    {
        for (const auto name : species)
        {
            const auto* mother = animalOf(name);
            ASSERT_NE(mother, nullptr);
            for (uint32_t i = 0; i < perSpecies; i++)
                ASSERT_NE(Animal::createNewborn(gameState(), *mother), nullptr);
        }
    }
};

TEST_F(ZooAwardBreeding, GrantedForRecentBirthsWithheldForPlacedAnimals)
{
    buildPark();
    EXPECT_EQ(facts().zooBornRecent, 0u) << "placed animals were not born here";
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestBreedingProgramme));

    bearYoung(kBreedingBorn / kBreedingSpecies);
    const auto collected = facts();
    EXPECT_EQ(collected.zooBornRecent, kBreedingBorn);
    EXPECT_EQ(collected.zooBornRecentSpecies, kBreedingSpecies);
    EXPECT_TRUE(GrantedWithinAYear(gameState(), ZooAwardId::kBestBreedingProgramme));
}

TEST_F(ZooAwardBreeding, BirthsOlderThanAYearDoNotCount)
{
    buildPark();
    bearYoung(kBreedingBorn);
    gameState().date.monthsElapsed = kBreedingWindowMonths - 1;
    EXPECT_EQ(facts().zooBornRecent, 2 * kBreedingBorn) << "a birth in the window";
    gameState().date.monthsElapsed = kBreedingWindowMonths;
    EXPECT_EQ(facts().zooBornRecent, 0u) << "the window is kBreedingWindowMonths long";
}

TEST_F(ZooAwardBreeding, OneSpeciesBreedingIsNotAProgramme)
{
    buildPark();
    bearYoung(kBreedingBorn, { kCapybara });
    EXPECT_EQ(facts().zooBornRecent, kBreedingBorn);
    EXPECT_EQ(facts().zooBornRecentSpecies, 1u);
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestBreedingProgramme));
}

// ---- best aquarium ----

class ZooAwardAquarium : public ZooAquariumFixture
{
protected:
    // Three stocked tanks of three kinds with three species (above the thresholds), in an open park.
    void buildTanks()
    {
        build();
        ASSERT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
        ASSERT_EQ(addTank(DisplayKind::jellyfish).error, GameActions::Status::ok);
        ASSERT_EQ(addTank(DisplayKind::sharkTunnel).error, GameActions::Status::ok);
        ASSERT_EQ(stock(0, "zoo.animal.clownfish", 2).error, GameActions::Status::ok);
        ASSERT_EQ(stock(1, "zoo.animal.moon_jelly", 2).error, GameActions::Status::ok);
        ASSERT_EQ(stock(2, "zoo.animal.blacktip_reef_shark", 1).error, GameActions::Status::ok);
        gameState().park.flags.set(ParkFlag::parkOpen);
    }

    void changeTank(size_t index, const std::function<void(AquariumTank&)>& change)
    {
        auto& state = GetZooState(gameState()).aquariums;
        auto changed = *state.find(ride);
        ASSERT_LT(index, changed.tanks.size());
        change(changed.tanks[index]);
        state = WithRecord(state, changed);
    }
};

TEST_F(ZooAwardAquarium, GrantedWhenTanksKeptWithheldWhenWaterLow)
{
    buildTanks();
    const auto collected = CollectZooAwardFacts(gameState(), gameState().park);
    EXPECT_EQ(collected.aquariumStockedTanks, 3u);
    EXPECT_EQ(collected.aquariumTankKinds, 3u);
    EXPECT_EQ(collected.aquariumSpecies, 3u);
    EXPECT_EQ(collected.aquariumMinCondition, kTankFull);
    EXPECT_TRUE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAquarium));

    changeTank(1, [](AquariumTank& tank) { tank.water = kAquariumMinCondition - 1; });
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAquarium)) << "a fouled tank";
    changeTank(1, [](AquariumTank& tank) {
        tank.water = kTankFull;
        tank.food = kAquariumMinCondition - 1;
    });
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAquarium)) << "a hungry tank";
}

TEST_F(ZooAwardAquarium, WithheldForTooFewStockedTanksOrAClosedAquarium)
{
    buildTanks();
    changeTank(1, [](AquariumTank& tank) { tank.stock.clear(); });
    changeTank(2, [](AquariumTank& tank) { tank.stock.clear(); });
    EXPECT_EQ(CollectZooAwardFacts(gameState(), gameState().park).aquariumStockedTanks, kAquariumTanks - 1)
        << "an empty tank is not stocked";
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAquarium));

    buildTanks();
    ASSERT_TRUE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAquarium));
    GetRide(ride)->status = RideStatus::closed;
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAquarium)) << "a closed aquarium shows nothing";
}

// ---- best animal encounters ----

class ZooAwardEncounters : public ZooEncounterFlowFixture
{
protected:
    void SetUp() override
    {
        ZooEncounterFlowFixture::SetUp();
        buildPens({ {} });
    }

    ZooAwardFacts facts()
    {
        return CollectZooAwardFacts(gameState(), gameState().park);
    }
};

TEST_F(ZooAwardEncounters, GrantedWhenSessionsServedWithheldAtMaxStress)
{
    zoo().encounters.totals.sold = kEncountersSold;
    const auto collected = facts();
    EXPECT_EQ(collected.encounterKiosksOpen, 1u);
    EXPECT_EQ(collected.encountersSold, kEncountersSold);
    EXPECT_FALSE(collected.encounterCapBreached);
    EXPECT_TRUE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAnimalEncounters));

    auto animals = animalsOf(pens[0]);
    ASSERT_FALSE(animals.empty());
    animals.front()->stress = kMaxStress;
    EXPECT_TRUE(facts().encounterCapBreached);
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAnimalEncounters)) << "an animal at the stress cap";
}

TEST_F(ZooAwardEncounters, WithheldWithFewSessionsOrAnAnimalBelowTheWelfareFloor)
{
    zoo().encounters.totals.sold = kEncountersSold - 1;
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAnimalEncounters)) << "one session short";

    zoo().encounters.totals.sold = kEncountersSold;
    ASSERT_TRUE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAnimalEncounters));
    animalsOf(pens[0]).front()->welfare = kServerMinWelfare - 1;
    EXPECT_TRUE(facts().encounterCapBreached);
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestAnimalEncounters)) << "a poorly kept animal on show";
}

// ---- best walk-through exhibits ----

class ZooAwardWalkThrough : public ZooExhibitFixture
{
protected:
    // Two macaws or capybaras in the exhibit at welfare 200, and `viewers` guests in the park who have viewed it.
    void populate(std::string_view species, uint32_t viewers, uint8_t welfare = 200)
    {
        const auto index = loadSpeciesObject(species);
        ASSERT_NE(index, kObjectEntryIndexNull);
        const auto pen = encloseAround({ 5, 4 });
        ASSERT_FALSE(pen.IsNull());
        for (int32_t i = 0; i < 2; i++)
            ASSERT_NE(spawnAnimal({ 4 + i, 4 }, pen, index), nullptr);
        tick(1);
        for (auto* animal : EntityList<Animal>())
            animal->welfare = welfare;
        const auto centre = TileCoordsXY{ 8, 8 }.toCoordsXY().toTileCentre();
        for (uint32_t i = 0; i < viewers; i++)
        {
            auto* guest = Guest::generate({ centre, TileElementHeight(centre) });
            ASSERT_NE(guest, nullptr);
            guest->outsideOfPark = false;
            GetZooState(gameState()).viewHistory.recordFor(guest->id, guest->peepId).addViewedPen(pen);
        }
        gameState().park.numGuestsInPark = viewers;
    }

    ZooAwardFacts facts()
    {
        return CollectZooAwardFacts(gameState(), gameState().park);
    }
};

TEST_F(ZooAwardWalkThrough, GrantedWithViewersWithheldWithFewOrAnUnwellExhibit)
{
    buildAviary();
    populate(kMacawId, kWalkThroughViewers);
    const auto collected = facts();
    EXPECT_EQ(collected.walkThroughViewers, kWalkThroughViewers);
    EXPECT_GE(collected.walkThroughMeanWelfare, kWalkThroughWelfare);
    EXPECT_TRUE(GrantedWithinAYear(gameState(), ZooAwardId::kBestWalkThroughExhibits));

    for (auto* animal : EntityList<Animal>())
        animal->welfare = kWalkThroughWelfare - 1;
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestWalkThroughExhibits)) << "an unwell exhibit";
}

TEST_F(ZooAwardWalkThrough, WithheldWithTooFewViewersAndInAPlainPen)
{
    buildAviary();
    populate(kMacawId, kWalkThroughViewers - 1);
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestWalkThroughExhibits)) << "one viewer short";
}

TEST_F(ZooAwardWalkThrough, APlainPenIsNotAWalkThroughExhibit)
{
    buildPen();
    populate(kCapybara, kWalkThroughViewers + 4);
    EXPECT_EQ(facts().walkThroughViewers, 0u) << "pens are not exhibits";
    EXPECT_FALSE(GrantedWithinAYear(gameState(), ZooAwardId::kBestWalkThroughExhibits));
}
