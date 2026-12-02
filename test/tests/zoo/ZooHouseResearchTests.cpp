/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3832: an animal house (or the aquarium) is only on offer where a species can live in it, researching the building
// brings the first species it can hold, and a house-only species never waits ahead of every building that can hold it.

#include "ZooTestFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/zoo/aquarium/HouseTheme.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <openrct2/zoo/research/HouseResearchGate.h>

#include <algorithm>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kAquarium = "zoo.ride.aquarium";
    constexpr std::string_view kReptileHouse = "zoo.ride.house_reptile";
    constexpr std::string_view kBirdHouse = "zoo.ride.house_bird";
    constexpr std::string_view kJungleHouse = "zoo.ride.house_jungle";
    constexpr std::string_view kNocturnalHouse = "zoo.ride.house_nocturnal";
    constexpr std::string_view kSmallMammalHouse = "zoo.ride.house_small_mammal";
    constexpr std::string_view kBlueIguana = "zoo.animal.blue_iguana";
    constexpr std::string_view kKingCobra = "zoo.animal.king_cobra";
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    constexpr std::string_view kCapybara = "zoo.animal.capybara";

    // ---- the planner on its own, with species made up from kinds and themes ----
    constexpr ObjectEntryIndex kReptileHouseEntry = 10;
    constexpr ObjectEntryIndex kBirdHouseEntry = 11;
    constexpr ObjectEntryIndex kAquariumEntry = 12;
    constexpr ObjectEntryIndex kIguana = 1;
    constexpr ObjectEntryIndex kCobra = 2;
    constexpr ObjectEntryIndex kFinch = 3;
    constexpr ObjectEntryIndex kFish = 4;
    constexpr ObjectEntryIndex kZebra = 5;

    ResearchItem Building(ObjectEntryIndex entry)
    {
        return ResearchItem(Research::EntryType::ride, entry, RIDE_TYPE_AQUARIUM, ResearchCategory::shop, 0);
    }

    GateSpecies Species(ObjectEntryIndex entry, DisplayKind kind, HouseTheme theme)
    {
        GateSpecies species;
        species.entry = entry;
        species.traits.kinds = DisplayKindBit(kind);
        species.traits.themes = HouseThemeBit(theme);
        return species;
    }

    HouseGateInput Input()
    {
        HouseGateInput input;
        input.species = { Species(kIguana, DisplayKind::terrarium, HouseTheme::reptile),
                          Species(kCobra, DisplayKind::terrarium, HouseTheme::reptile),
                          Species(kFinch, DisplayKind::aviaryRoom, HouseTheme::bird),
                          Species(kFish, DisplayKind::reef, HouseTheme::aquarium) };
        input.houses = { { Building(kReptileHouseEntry), HouseTheme::reptile, false },
                         { Building(kBirdHouseEntry), HouseTheme::bird, false },
                         { Building(kAquariumEntry), HouseTheme::aquarium, false } };
        return input;
    }
} // namespace

TEST(HouseResearchGatePlanner, ASpeciesLivesInTheHousesOfItsThemeThatAllowItsKind)
{
    const auto iguana = Species(kIguana, DisplayKind::terrarium, HouseTheme::reptile).traits;
    EXPECT_TRUE(HouseHolds(HouseTheme::reptile, iguana));
    EXPECT_FALSE(HouseHolds(HouseTheme::bird, iguana)) << "not its theme";
    // A jungle terrarium species is placeable in a reptile house by kind, but belongs to the jungle house.
    const auto jungle = Species(kCobra, DisplayKind::terrarium, HouseTheme::jungle).traits;
    EXPECT_TRUE(HouseHolds(HouseTheme::jungle, jungle));
    EXPECT_FALSE(HouseHolds(HouseTheme::reptile, jungle));
    // A species of the theme in a kind the house does not allow cannot be placed there at all.
    const auto wrongKind = Species(kFinch, DisplayKind::reef, HouseTheme::bird).traits;
    EXPECT_FALSE(HouseHolds(HouseTheme::bird, wrongKind));
}

TEST(HouseResearchGatePlanner, ABuildingStartsAvailableWhenBuiltOrASpeciesItHoldsIsAvailable)
{
    auto input = Input();
    input.houses[0].built = true;                                     // the reptile house stands in the park
    input.research = { AnimalResearchItem(kIguana), AnimalResearchItem(kCobra), // waiting
                       AnimalResearchItem(kZebra) };
    // The bird house holds the finch, which is not waiting: available at the start.
    const auto plan = PlanHouseResearch(input);
    EXPECT_EQ(plan.invented, (std::vector<ObjectEntryIndex>{ kReptileHouseEntry, kBirdHouseEntry, kAquariumEntry }));
    EXPECT_EQ(plan.research, input.research) << "available buildings are not researched";
}

TEST(HouseResearchGatePlanner, ABuildingWhoseSpeciesAreAllResearchedIsResearchedJustAheadOfTheFirstOfThem)
{
    auto input = Input();
    input.research = { AnimalResearchItem(kZebra), AnimalResearchItem(kCobra), AnimalResearchItem(kIguana),
                       AnimalResearchItem(kFinch), AnimalResearchItem(kFish) };
    const auto plan = PlanHouseResearch(input);
    EXPECT_TRUE(plan.invented.empty());
    EXPECT_TRUE(plan.unload.empty());
    EXPECT_EQ(
        plan.research, (std::vector<ResearchItem>{ AnimalResearchItem(kZebra), Building(kReptileHouseEntry),
                                                   AnimalResearchItem(kCobra), AnimalResearchItem(kIguana),
                                                   Building(kBirdHouseEntry), AnimalResearchItem(kFinch),
                                                   Building(kAquariumEntry), AnimalResearchItem(kFish) }));
    EXPECT_TRUE(plan.stranded.empty());
}

TEST(HouseResearchGatePlanner, ABuildingNoSpeciesCouldLiveInLeavesTheScenario)
{
    auto input = Input();
    input.species = { Species(kIguana, DisplayKind::terrarium, HouseTheme::reptile) };
    input.research = { AnimalResearchItem(kIguana) };
    const auto plan = PlanHouseResearch(input);
    EXPECT_EQ(plan.unload, (std::vector<ObjectEntryIndex>{ kBirdHouseEntry, kAquariumEntry }));
    EXPECT_EQ(plan.research, (std::vector<ResearchItem>{ Building(kReptileHouseEntry), AnimalResearchItem(kIguana) }));
}

TEST(HouseResearchGatePlanner, NoHouseOnlySpeciesWaitsAheadOfEveryBuildingThatCanHoldIt)
{
    auto input = Input();
    input.research = { AnimalResearchItem(kFinch), AnimalResearchItem(kFish), AnimalResearchItem(kCobra),
                       AnimalResearchItem(kIguana) };
    const auto plan = PlanHouseResearch(input);
    for (const auto& species : input.species)
    {
        const auto at = std::ranges::find(plan.research, AnimalResearchItem(species.entry));
        ASSERT_NE(at, plan.research.end());
        const bool buildingAhead = std::any_of(plan.research.begin(), at, [&](const ResearchItem& item) {
            return item.type == Research::EntryType::ride
                && std::ranges::any_of(input.houses, [&](const GateHouse& house) {
                       return house.item.entryIndex == item.entryIndex && HouseHolds(house.theme, species.traits);
                   });
        });
        EXPECT_TRUE(buildingAhead) << "species " << species.entry << " has no building ahead of it";
    }
}

TEST(HouseResearchGatePlanner, ResearchingABuildingBringsTheFirstWaitingSpeciesItHolds)
{
    const std::vector<ResearchItem> waiting{ AnimalResearchItem(kZebra), AnimalResearchItem(kFinch),
                                             AnimalResearchItem(kCobra), AnimalResearchItem(kIguana) };
    const auto species = Input().species;
    const TankSpeciesLookup lookup = [&](ObjectEntryIndex index) -> const DisplaySpeciesTraits* {
        const auto it = std::ranges::find(species, index, &GateSpecies::entry);
        return it == species.end() ? nullptr : &it->traits;
    };
    EXPECT_EQ(BundledSpecies(HouseTheme::reptile, waiting, lookup), AnimalResearchItem(kCobra))
        << "the first reptile species in list order, past the zebra and the finch";
    EXPECT_EQ(BundledSpecies(HouseTheme::bird, waiting, lookup), AnimalResearchItem(kFinch));
    EXPECT_FALSE(BundledSpecies(HouseTheme::aquarium, waiting, lookup).has_value());
}

// ---- through the engine: a built park and the research clock ----
class ZooHouseResearch : public ZooTestFixture
{
protected:
    ObjectEntryIndex entryOf(std::string_view id)
    {
        return context->GetObjectManager().GetLoadedObjectEntryIndex(id);
    }

    bool isLoaded(std::string_view id)
    {
        return entryOf(id) != kObjectEntryIndexNull;
    }

    bool isWaiting(const ResearchItem& item)
    {
        return std::ranges::find(gameState().researchItemsUninvented, item) != gameState().researchItemsUninvented.end();
    }

    ResearchItem houseItem(std::string_view id)
    {
        const auto entry = entryOf(id);
        const auto type = GetRideEntryByIndex(entry)->GetFirstNonNullRideType();
        return ResearchItem(Research::EntryType::ride, entry, type, GetRideTypeDescriptor(type).GetResearchCategory(), 0);
    }

    ResearchItem speciesItem(std::string_view id)
    {
        return AnimalResearchItem(entryOf(id));
    }

    // A park with only these species loaded and `starting` available; `waiting` are on the research list in order.
    void buildPark(std::vector<std::string_view> starting, std::vector<std::string_view> waiting, bool gate)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll();
        builder.unloadSpecies(ScriptedParkBuilder::kEverySpeciesObject);
        builder.researchAnimals(starting, waiting);
        if (gate)
            builder.gateHouseResearch();
        const auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    // Runs the research clock until `item` is invented; false when it never is.
    bool researchUntilInvented(const ResearchItem& item)
    {
        auto& gs = gameState();
        gs.researchPriorities = EnumToFlag(ResearchCategory::module) | EnumToFlag(ResearchCategory::shop);
        gs.researchFundingLevel = RESEARCH_FUNDING_MAXIMUM;
        gs.researchProgressStage = RESEARCH_STAGE_INITIAL_RESEARCH;
        gs.researchProgress = 0;
        gs.researchNextItem = std::nullopt;
        for (int32_t i = 1; i <= 40000 && isWaiting(item); i++)
        {
            gs.currentTicks = static_cast<uint32_t>(i) * 32;
            ResearchUpdate();
        }
        return !isWaiting(item);
    }
};

TEST_F(ZooHouseResearch, AHouseStartsAvailableOnlyWithASpeciesToPutInIt)
{
    buildPark({ kCapybara, kBlueIguana }, { kKingCobra }, true);
    EXPECT_TRUE(isLoaded(kReptileHouse));
    EXPECT_TRUE(RideEntryIsInvented(entryOf(kReptileHouse))) << "the iguana is available";
    EXPECT_FALSE(isWaiting(houseItem(kReptileHouse)));
    for (const auto id : { kBirdHouse, kJungleHouse, kNocturnalHouse, kSmallMammalHouse, kAquarium })
        EXPECT_FALSE(isLoaded(id)) << id << " has no species at all here";
}

TEST_F(ZooHouseResearch, AHouseWithOnlyResearchSpeciesIsResearchedJustAheadOfTheFirstOfThem)
{
    buildPark({ kCapybara }, { kKingCobra, kBlueIguana }, true);
    ASSERT_TRUE(isLoaded(kReptileHouse));
    EXPECT_TRUE(isWaiting(houseItem(kReptileHouse)));
    const auto& list = gameState().researchItemsUninvented;
    const auto house = std::ranges::find(list, houseItem(kReptileHouse));
    ASSERT_NE(house, list.end());
    ASSERT_NE(house + 1, list.end());
    EXPECT_EQ(*(house + 1), speciesItem(kKingCobra)) << "just ahead of the first species it holds";
}

TEST_F(ZooHouseResearch, ResearchingTheHouseBringsTheFirstSpeciesItHoldsAndNoMore)
{
    buildPark({ kCapybara }, { kKingCobra, kBlueIguana }, true);
    ASSERT_TRUE(researchUntilInvented(houseItem(kReptileHouse)));
    EXPECT_TRUE(RideEntryIsInvented(entryOf(kReptileHouse)));
    EXPECT_FALSE(isWaiting(speciesItem(kKingCobra))) << "the first reptile species comes with the house";
    EXPECT_TRUE(IsSpeciesResearched(gameState(), entryOf(kKingCobra)));
    EXPECT_TRUE(isWaiting(speciesItem(kBlueIguana))) << "the second is still to be researched";
}

TEST_F(ZooHouseResearch, TheAquariumComesWithTheFirstTankSpecies)
{
    buildPark({ kCapybara }, { kClownfish }, true);
    ASSERT_TRUE(isLoaded(kAquarium));
    EXPECT_TRUE(isWaiting(houseItem(kAquarium)));
    ASSERT_TRUE(researchUntilInvented(houseItem(kAquarium)));
    EXPECT_FALSE(isWaiting(speciesItem(kClownfish)));
}

TEST_F(ZooHouseResearch, AParkThatNeverAsksKeepsEveryLoadedHouseAvailable)
{
    buildPark({ kCapybara }, { kKingCobra }, false);
    EXPECT_TRUE(isLoaded(kBirdHouse));
    EXPECT_FALSE(isWaiting(houseItem(kBirdHouse))) << "an ungated park offers every loaded house, as before";
}

// A scenario replays every invented item at its start (ResearchResetCurrentItem); an available house must not take a
// species with it then, only a house that was researched does.
TEST_F(ZooHouseResearch, ReplayingAnAvailableHouseAtAScenarioStartTakesNoSpeciesWithIt)
{
    buildPark({ kCapybara, kBlueIguana }, { kKingCobra }, true);
    ASSERT_TRUE(RideEntryIsInvented(entryOf(kReptileHouse)));
    ResearchResetCurrentItem();
    EXPECT_TRUE(isWaiting(speciesItem(kKingCobra)));
}
