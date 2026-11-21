/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The zoo's awards (D-1709) on the module award seam (D-1708).

#include "ZooTestFixture.h"

#include <algorithm>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Award.h>
#include <openrct2/management/NewsItem.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/awards/ZooAwards.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string_view>

#ifdef ENABLE_SCRIPTING
    #include <openrct2/scripting/bindings/world/ScAward.hpp>
#endif

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;
using namespace OpenRCT2::Zoo::ZooAwardThreshold;

namespace
{
    constexpr std::string_view kCapybara = "zoo.animal.capybara";
    constexpr std::string_view kMeerkat = "zoo.animal.meerkat";
    constexpr std::string_view kCarousel = "rct2.ride.mgr1";
    constexpr std::string_view kObservationTower = "rct2.ride.obs1";

    // A zoo that earns nothing: one housed animal at middling welfare, no guests, no rating.
    ZooAwardFacts plain()
    {
        ZooAwardFacts facts;
        facts.housedAnimals = 1;
        facts.occupiedPens = 1;
        facts.housedWelfareSum = 128;
        facts.minHousedWelfare = 128;
        return facts;
    }

    bool earned(AwardType award, const ZooAwardFacts& facts)
    {
        return IsZooAwardEarned(award, facts);
    }

} // namespace

TEST(ZooAwardRules, BestZooNeedsThreePensHighWelfareNoEscapesAndRating)
{
    auto facts = plain();
    facts.housedAnimals = 3;
    facts.occupiedPens = kBestZooPens;
    facts.housedWelfareSum = 3 * kBestZooMeanWelfare;
    facts.parkRating = kBestZooParkRating;
    EXPECT_TRUE(earned(ZooAwardId::kBestZoo, facts));

    auto fewerPens = facts;
    fewerPens.occupiedPens--;
    EXPECT_FALSE(earned(ZooAwardId::kBestZoo, fewerPens));
    auto lowerWelfare = facts;
    lowerWelfare.housedWelfareSum--;
    EXPECT_FALSE(earned(ZooAwardId::kBestZoo, lowerWelfare));
    auto escaped = facts;
    escaped.unhousedAnimals = 1;
    EXPECT_FALSE(earned(ZooAwardId::kBestZoo, escaped));
    auto lowerRating = facts;
    lowerRating.parkRating--;
    EXPECT_FALSE(earned(ZooAwardId::kBestZoo, lowerRating));
}

TEST(ZooAwardRules, BestAnimalCareNeedsSixAnimalsAllWellKept)
{
    auto facts = plain();
    facts.housedAnimals = kBestCareAnimals;
    facts.minHousedWelfare = kBestCareMinWelfare;
    EXPECT_TRUE(earned(ZooAwardId::kBestAnimalCare, facts));
    facts.minHousedWelfare--;
    EXPECT_FALSE(earned(ZooAwardId::kBestAnimalCare, facts));
    facts.minHousedWelfare++;
    facts.housedAnimals--;
    EXPECT_FALSE(earned(ZooAwardId::kBestAnimalCare, facts));
}

TEST(ZooAwardRules, WorstAnimalCareForAnEscapeOrAQuarterPoorlyKept)
{
    EXPECT_FALSE(earned(ZooAwardId::kWorstAnimalCare, plain()));
    auto escaped = plain();
    escaped.unhousedAnimals = 1;
    EXPECT_TRUE(earned(ZooAwardId::kWorstAnimalCare, escaped));

    auto facts = plain();
    facts.housedAnimals = 8;
    facts.poorlyKeptAnimals = 2;
    EXPECT_TRUE(earned(ZooAwardId::kWorstAnimalCare, facts));
    facts.poorlyKeptAnimals = 1;
    EXPECT_FALSE(earned(ZooAwardId::kWorstAnimalCare, facts));

    ZooAwardFacts empty;
    EXPECT_FALSE(earned(ZooAwardId::kWorstAnimalCare, empty)) << "an empty zoo is not a cruel one";
}

TEST(ZooAwardRules, BestAnimalVarietyNeedsFourWellKeptSpecies)
{
    auto facts = plain();
    facts.wellKeptSpecies = kVarietySpecies;
    EXPECT_TRUE(earned(ZooAwardId::kBestAnimalVariety, facts));
    facts.wellKeptSpecies--;
    EXPECT_FALSE(earned(ZooAwardId::kBestAnimalVariety, facts));
}

TEST(ZooAwardRules, MostLovedAnimalsNeedsAQuarterOfTwentyGuests)
{
    auto facts = plain();
    facts.guests = kLovedGuests;
    facts.guestsWithFavouriteSpecies = kLovedGuests / kLovedShareDivisor;
    EXPECT_TRUE(earned(ZooAwardId::kMostLovedAnimals, facts));
    facts.guestsWithFavouriteSpecies--;
    EXPECT_FALSE(earned(ZooAwardId::kMostLovedAnimals, facts));
    facts.guests = kLovedGuests - 1;
    facts.guestsWithFavouriteSpecies = facts.guests;
    EXPECT_FALSE(earned(ZooAwardId::kMostLovedAnimals, facts));
}

TEST(ZooAwardRules, WorstCareAndTheCareAwardsExcludeEachOther)
{
    AwardTypes worst;
    worst.set(ZooAwardId::kWorstAnimalCare);
    EXPECT_TRUE(IsZooAwardExcluded(ZooAwardId::kBestZoo, worst));
    EXPECT_TRUE(IsZooAwardExcluded(ZooAwardId::kBestAnimalCare, worst));
    EXPECT_FALSE(IsZooAwardExcluded(ZooAwardId::kBestAnimalVariety, worst));

    for (auto best : { ZooAwardId::kBestZoo, ZooAwardId::kBestAnimalCare })
    {
        AwardTypes active;
        active.set(best);
        EXPECT_TRUE(IsZooAwardExcluded(ZooAwardId::kWorstAnimalCare, active));
    }
    EXPECT_FALSE(IsZooAwardExcluded(ZooAwardId::kWorstAnimalCare, AwardTypes{}));
}

TEST(ZooAwardRules, BestGentleRidesNeedsTwoRideTypes)
{
    auto facts = plain();
    facts.gentleRideTypes = kGentleRideTypes;
    EXPECT_TRUE(earned(ZooAwardId::kBestGentleRides, facts));
    facts.gentleRideTypes--;
    EXPECT_FALSE(earned(ZooAwardId::kBestGentleRides, facts)) << "one ride type is not a selection";
}

TEST(ZooAwardRules, BestBreedingProgrammeNeedsFourRecentBirthsOverTwoSpecies)
{
    auto facts = plain();
    facts.zooBornRecent = kBreedingBorn;
    facts.zooBornRecentSpecies = kBreedingSpecies;
    EXPECT_TRUE(earned(ZooAwardId::kBestBreedingProgramme, facts));

    auto fewBirths = facts;
    fewBirths.zooBornRecent--;
    EXPECT_FALSE(earned(ZooAwardId::kBestBreedingProgramme, fewBirths));
    auto oneSpecies = facts;
    oneSpecies.zooBornRecentSpecies--;
    EXPECT_FALSE(earned(ZooAwardId::kBestBreedingProgramme, oneSpecies)) << "one species breeding is not a programme";
}

TEST(ZooAwardRules, BestAquariumNeedsVariedWellKeptTanks)
{
    auto facts = plain();
    facts.aquariumStockedTanks = kAquariumTanks;
    facts.aquariumTankKinds = kAquariumTankKinds;
    facts.aquariumSpecies = kAquariumSpecies;
    facts.aquariumMinCondition = kAquariumMinCondition;
    EXPECT_TRUE(earned(ZooAwardId::kBestAquarium, facts));

    auto fewTanks = facts;
    fewTanks.aquariumStockedTanks--;
    EXPECT_FALSE(earned(ZooAwardId::kBestAquarium, fewTanks));
    auto oneKind = facts;
    oneKind.aquariumTankKinds--;
    EXPECT_FALSE(earned(ZooAwardId::kBestAquarium, oneKind));
    auto fewSpecies = facts;
    fewSpecies.aquariumSpecies--;
    EXPECT_FALSE(earned(ZooAwardId::kBestAquarium, fewSpecies));
    auto runDown = facts;
    runDown.aquariumMinCondition--;
    EXPECT_FALSE(earned(ZooAwardId::kBestAquarium, runDown));
}

TEST(ZooAwardRules, BestAnimalEncountersNeedsAnOpenKioskSessionsAndTheCapHeld)
{
    auto facts = plain();
    facts.encounterKiosksOpen = kEncounterKiosks;
    facts.encountersSold = kEncountersSold;
    EXPECT_TRUE(earned(ZooAwardId::kBestAnimalEncounters, facts));

    auto noKiosk = facts;
    noKiosk.encounterKiosksOpen--;
    EXPECT_FALSE(earned(ZooAwardId::kBestAnimalEncounters, noKiosk));
    auto fewSessions = facts;
    fewSessions.encountersSold--;
    EXPECT_FALSE(earned(ZooAwardId::kBestAnimalEncounters, fewSessions));
    auto breached = facts;
    breached.encounterCapBreached = true;
    EXPECT_FALSE(earned(ZooAwardId::kBestAnimalEncounters, breached)) << "tired animals on show earn nothing";
}

TEST(ZooAwardRules, BestWalkThroughExhibitsNeedsWelfareAndViewers)
{
    auto facts = plain();
    facts.walkThroughMeanWelfare = kWalkThroughWelfare;
    facts.walkThroughViewers = kWalkThroughViewers;
    EXPECT_TRUE(earned(ZooAwardId::kBestWalkThroughExhibits, facts));

    auto unwell = facts;
    unwell.walkThroughMeanWelfare--;
    EXPECT_FALSE(earned(ZooAwardId::kBestWalkThroughExhibits, unwell));
    auto empty = facts;
    empty.walkThroughViewers--;
    EXPECT_FALSE(earned(ZooAwardId::kBestWalkThroughExhibits, empty));
}

TEST(ZooAwardRules, EarnedSetDropsTheBestCareAwardsWhileWorstCareIsEarned)
{
    // An escaped animal beside six well-kept ones: both worst care and best care hold on their own.
    auto facts = plain();
    facts.housedAnimals = kBestCareAnimals;
    facts.housedWelfareSum = kBestCareAnimals * 200u;
    facts.minHousedWelfare = 200;
    facts.unhousedAnimals = 1;
    ASSERT_TRUE(earned(ZooAwardId::kWorstAnimalCare, facts));
    ASSERT_TRUE(earned(ZooAwardId::kBestAnimalCare, facts));

    const auto set = ZooAwardsEarned(facts, AwardTypes{});
    EXPECT_TRUE(set.has(ZooAwardId::kWorstAnimalCare)) << "a neglected zoo still hears of it";
    EXPECT_FALSE(set.has(ZooAwardId::kBestAnimalCare)) << "the rotation never offers the two together";

    facts.unhousedAnimals = 0;
    const auto well = ZooAwardsEarned(facts, AwardTypes{});
    EXPECT_TRUE(well.has(ZooAwardId::kBestAnimalCare));
    EXPECT_FALSE(well.has(ZooAwardId::kWorstAnimalCare));

    AwardTypes active;
    active.set(ZooAwardId::kBestAnimalCare);
    EXPECT_FALSE(ZooAwardsEarned(facts, active).has(ZooAwardId::kBestAnimalCare)) << "an active award is not earned again";
}

class ZooAwards : public ZooTestFixture
{
protected:
    // Two fenced pens: three capybaras in one, three meerkats in the other, all at welfare 200.
    void buildPark()
    {
        seed();
        ScriptedParkBuilder builder(gameState(), *context);
        const auto result = builder.map(16, 16)
                                .flatLand(14)
                                .ownAll()
                                .fenceRect({ 2, 2 }, { 6, 6 })
                                .fenceRect({ 9, 9 }, { 13, 13 })
                                .animal({ 3, 3 }, kCapybara)
                                .animal({ 4, 4 }, kCapybara)
                                .animal({ 5, 5 }, kCapybara)
                                .animal({ 10, 10 }, kMeerkat)
                                .animal({ 11, 11 }, kMeerkat)
                                .animal({ 12, 12 }, kMeerkat)
                                .openPark()
                                .finish();
        ASSERT_TRUE(result.success) << result.error;
        setWelfare(200);
        AwardReset();
        seed();
    }

    void setWelfare(uint8_t welfare)
    {
        for (auto* animal : EntityList<Animal>())
            animal->welfare = welfare;
    }

    void updateAt(uint32_t monthsElapsed)
    {
        gameState().date.monthsElapsed = monthsElapsed;
        AwardUpdateAll();
    }

    Animal* animalOf(std::string_view species)
    {
        const auto index = context->GetObjectManager().GetLoadedObjectEntryIndex(species);
        for (auto* animal : EntityList<Animal>())
        {
            if (animal->speciesIndex == index)
                return animal;
        }
        return nullptr;
    }

    bool hasAward(AwardType type)
    {
        const auto& awards = gameState().park.currentAwards;
        return std::any_of(awards.begin(), awards.end(), [type](const Award& award) { return award.type == type; });
    }

    ZooAwardFacts facts()
    {
        return CollectZooAwardFacts(gameState(), gameState().park);
    }
};

TEST_F(ZooAwards, FactsComeFromAnimalsAndGuests)
{
    buildPark();
    auto collected = facts();
    EXPECT_EQ(collected.housedAnimals, 6u);
    EXPECT_EQ(collected.unhousedAnimals, 0u);
    EXPECT_EQ(collected.occupiedPens, 2u);
    EXPECT_EQ(collected.housedWelfareSum, 1200u);
    EXPECT_EQ(collected.minHousedWelfare, 200);
    EXPECT_EQ(collected.wellKeptSpecies, 2u);
    EXPECT_EQ(collected.guestsWithFavouriteSpecies, 0u);

    // One capybara escaped and one meerkat poorly kept.
    auto* capybara = animalOf(kCapybara);
    auto* meerkat = animalOf(kMeerkat);
    ASSERT_NE(capybara, nullptr);
    ASSERT_NE(meerkat, nullptr);
    capybara->state = AnimalState::unhoused;
    meerkat->welfare = kPoorWelfare - 1;
    collected = facts();
    EXPECT_EQ(collected.housedAnimals, 5u);
    EXPECT_EQ(collected.unhousedAnimals, 1u);
    EXPECT_EQ(collected.poorlyKeptAnimals, 1u);
    EXPECT_EQ(collected.minHousedWelfare, kPoorWelfare - 1);
    EXPECT_EQ(collected.wellKeptSpecies, 2u) << "meerkats' mean is (2*200+63)/3";

    // Guests count when they are in the park and have a favourite species.
    const auto centre = TileCoordsXY{ 8, 8 }.toCoordsXY().toTileCentre();
    for (int i = 0; i < 2; i++)
    {
        auto* guest = Guest::generate({ centre, TileElementHeight(centre) });
        ASSERT_NE(guest, nullptr);
        guest->outsideOfPark = false;
        if (i == 0)
            GetZooState(gameState()).viewHistory.recordFor(guest->id, guest->peepId).favouriteSpecies = 0;
    }
    EXPECT_EQ(facts().guestsWithFavouriteSpecies, 1u);
}

TEST_F(ZooAwards, WellKeptZooIsGrantedBestAnimalCareInItsMonth)
{
    buildPark();
    // The only award this zoo earns, so any month offers it (D-3540: rotation is over earned awards).
    updateAt(7);
    ASSERT_TRUE(hasAward(ZooAwardId::kBestAnimalCare));

    // What the park window and the news show.
    EXPECT_TRUE(AwardIsPositive(ZooAwardId::kBestAnimalCare));
    EXPECT_EQ(AwardGetText(ZooAwardId::kBestAnimalCare), STR_ZOO_AWARD_BEST_ANIMAL_CARE);
    EXPECT_EQ(AwardGetNews(ZooAwardId::kBestAnimalCare), STR_ZOO_NEWS_AWARD_BEST_ANIMAL_CARE);
#ifdef ENABLE_SCRIPTING
    EXPECT_EQ(Scripting::AwardTypeToString(ZooAwardId::kBestAnimalCare), std::optional<std::string>("bestAnimalCare"));
    EXPECT_EQ(Scripting::StringToAwardType("worstAnimalCare"), ZooAwardId::kWorstAnimalCare);
#endif
}

TEST_F(ZooAwards, EscapeEarnsWorstAnimalCareUnlessACareAwardIsActive)
{
    buildPark();
    animalOf(kCapybara)->state = AnimalState::unhoused;
    updateAt(7);
    EXPECT_TRUE(hasAward(ZooAwardId::kWorstAnimalCare));
    EXPECT_FALSE(AwardIsPositive(ZooAwardId::kWorstAnimalCare));

    buildPark();
    updateAt(7);
    ASSERT_TRUE(hasAward(ZooAwardId::kBestAnimalCare));
    animalOf(kCapybara)->state = AnimalState::unhoused;
    updateAt(7);
    EXPECT_FALSE(hasAward(ZooAwardId::kWorstAnimalCare)) << "best care this year excludes worst care";
}

namespace
{
    constexpr uint8_t kLandHeight = 14;

    int32_t GroundZ(const TileCoordsXY& tile)
    {
        return MapGetSurfaceElementAt(tile)->getBaseZ();
    }
} // namespace

// A zoo with RCT2's carousel and, when asked, an observation tower: two gentle ride types (D-3542). Ratings are set
// directly: the award reads them and their calculation is upstream's.
class ZooGentleRides : public ZooAwards
{
protected:
    ScriptedParkResult buildRides(bool tower, bool zooPark = true)
    {
        seed();
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(20, 20).flatLand(kLandHeight).ownAll();
        if (zooPark)
            builder.loadObject(ScriptedParkBuilder::kDefaultSpecies).ridesEnabled(false);
        else
            builder.unloadSpecies(ScriptedParkBuilder::kEverySpeciesObject);
        builder.ride(kCarousel)
            .track(TrackElemType::flatTrack3x3, { 10, 10 }, 0, GroundZ({ 10, 10 }))
            .rideEntrance({ 10, 8 })
            .rideExit({ 10, 12 })
            .openRide();
        if (tower)
        {
            builder.ride(kObservationTower)
                .track(TrackElemType::towerBase, { 4, 4 }, 0, GroundZ({ 4, 4 }))
                .rideEntrance({ 4, 2 })
                .rideExit({ 4, 6 })
                .openRide();
        }
        auto built = builder.openPark().finish();
        if (built.success)
        {
            for (const auto id : built.rides)
                GetRide(id)->ratings = { kGentleRideExcitement, 100, 50 };
        }
        AwardReset();
        return built;
    }

    // Offers the month's award for two years, keeping only the gentle-ride award between months.
    void runTwoYears()
    {
        auto& awards = gameState().park.currentAwards;
        for (uint32_t month = 0; month < 24; month++)
        {
            updateAt(month);
            for (const auto& award : awards)
                EXPECT_FALSE(Sim::IsRideAward(award.type)) << "upstream's ride awards stay hidden, month " << month;
            std::erase_if(awards, [](const Award& a) { return a.type != ZooAwardId::kBestGentleRides; });
        }
    }
};

TEST_F(ZooGentleRides, GrantedForTwoRideTypesWithheldForOne)
{
    for (const bool tower : { false, true })
    {
        const auto built = buildRides(tower);
        ASSERT_TRUE(built.success) << built.error;
        ASSERT_EQ(built.rides.size(), tower ? 2u : 1u);
        for (const auto id : built.rides)
            ASSERT_EQ(GetRide(id)->status, RideStatus::open);
        runTwoYears();
        EXPECT_EQ(hasAward(ZooAwardId::kBestGentleRides), tower) << (tower ? "carousel and tower" : "carousel alone");
    }
}

TEST_F(ZooGentleRides, NotCountedInAParkWithoutSpecies)
{
    const auto built = buildRides(true, false);
    ASSERT_TRUE(built.success) << built.error;
    ASSERT_EQ(built.rides.size(), 2u);
    EXPECT_EQ(facts().gentleRideTypes, 0u) << "an upstream park keeps upstream's awards";
}

TEST_F(ZooGentleRides, WithheldWhenARideIsDullOrClosed)
{
    const auto built = buildRides(true);
    ASSERT_TRUE(built.success) << built.error;
    ASSERT_EQ(built.rides.size(), 2u);
    EXPECT_EQ(facts().gentleRideTypes, 2u);

    GetRide(built.rides[1])->ratings.excitement = kGentleRideExcitement - 1;
    EXPECT_EQ(facts().gentleRideTypes, 1u) << "a dull ride does not count";
    GetRide(built.rides[1])->ratings.excitement = kGentleRideExcitement;
    GetRide(built.rides[1])->status = RideStatus::closed;
    EXPECT_EQ(facts().gentleRideTypes, 1u) << "a closed ride does not count";
}

TEST_F(ZooAwards, ZooRegistersItsAwards)
{
    const auto& awards = context->GetSimModules().awards();
    EXPECT_EQ(awards.size(), 10u);
    for (auto id : { ZooAwardId::kBestZoo, ZooAwardId::kBestAnimalCare, ZooAwardId::kWorstAnimalCare,
                     ZooAwardId::kBestAnimalVariety, ZooAwardId::kMostLovedAnimals, ZooAwardId::kBestGentleRides,
                     ZooAwardId::kBestBreedingProgramme, ZooAwardId::kBestAquarium, ZooAwardId::kBestAnimalEncounters,
                     ZooAwardId::kBestWalkThroughExhibits })
    {
        const auto* descriptor = awards.find(id);
        ASSERT_NE(descriptor, nullptr);
        EXPECT_EQ(awards.findByScriptName(descriptor->scriptName), descriptor);
    }
}
