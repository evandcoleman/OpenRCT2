/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M18 step 3 (D-2802, D-2803): a zoo park's research uses zoo labels on the existing categories, and files the
// junior coaster and boat hire under Family rides (gentle). The remap is computed when read: the saved category byte
// never changes, and upstream parks keep upstream's names and categories.

#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/ride/NewRideViewOrder.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <openrct2/zoo/rides/ZooRideSet.h>

#include <algorithm>
#include <array>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr std::string_view kCarousel = "rct2.ride.mgr1";
    constexpr std::string_view kJuniorCoaster = "rct2.ride.zldb";
    constexpr std::string_view kBoatHire = "rct2.ride.rboat";
    constexpr std::string_view kBurgerBar = "rct2.ride.burgb";
    constexpr std::string_view kAquarium = "zoo.ride.aquarium";
    constexpr std::array<std::string_view, 5> kHouses{ "zoo.ride.house_reptile", "zoo.ride.house_bird",
                                                       "zoo.ride.house_jungle", "zoo.ride.house_small_mammal",
                                                       "zoo.ride.house_nocturnal" };
} // namespace

class ZooResearchCategory : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kMonorail) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
    }

    void buildPark(bool zoo)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll();
        if (zoo)
            builder.loadObject(ScriptedParkBuilder::kDefaultSpecies);
        else
            builder.unloadSpecies(ScriptedParkBuilder::kEverySpeciesObject);
        for (auto id : { kMonorail, kCarousel, kJuniorCoaster, kBoatHire, kBurgerBar })
            builder.loadObject(id);
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    // The research item for a loaded ride object, with the category upstream saves for it.
    ResearchItem rideItem(std::string_view id)
    {
        const auto entry = context->GetObjectManager().GetLoadedObjectEntryIndex(id);
        const auto* rideEntry = GetRideEntryByIndex(entry);
        const auto type = rideEntry->GetFirstNonNullRideType();
        return ResearchItem(Research::EntryType::ride, entry, type, GetRideTypeDescriptor(type).GetResearchCategory(), 0);
    }

    bool saveAndReload()
    {
        MemoryStream ms;
        ParkFileExporter().Export(gameState(), ms, kParkFileNetCompressionLevel);
        ms.SetPosition(0);
        return context->LoadParkFromStream(&ms, "");
    }

    // Runs research from the start of a new item until one is chosen; returns it.
    std::optional<ResearchItem> nextDesign(const std::vector<ResearchItem>& uninvented, uint8_t priorities)
    {
        auto& gs = gameState();
        gs.researchItemsUninvented = uninvented;
        gs.researchPriorities = priorities;
        gs.researchFundingLevel = RESEARCH_FUNDING_MAXIMUM;
        gs.researchProgressStage = RESEARCH_STAGE_INITIAL_RESEARCH;
        gs.researchProgress = 0;
        gs.researchNextItem = std::nullopt;
        for (int32_t i = 1; i <= 20000 && !gs.researchNextItem.has_value(); i++)
        {
            gs.currentTicks = static_cast<uint32_t>(i) * 32;
            ResearchUpdate();
        }
        return gs.researchNextItem;
    }
};

TEST_F(ZooResearchCategory, ZooParkUsesZooLabels)
{
    buildPark(true);
    EXPECT_EQ(rideItem(kMonorail).getCategoryName(), STR_ZOO_RESEARCH_TRANSPORT);
    EXPECT_EQ(rideItem(kCarousel).getCategoryName(), STR_ZOO_RESEARCH_FAMILY_RIDES);
    EXPECT_EQ(rideItem(kJuniorCoaster).getCategoryName(), STR_ZOO_RESEARCH_FAMILY_RIDES);
    EXPECT_EQ(rideItem(kBoatHire).getCategoryName(), STR_ZOO_RESEARCH_FAMILY_RIDES);
    EXPECT_EQ(rideItem(kBurgerBar).getCategoryName(), STR_ZOO_RESEARCH_GUEST_SERVICES);
    EXPECT_EQ(rideItem(kBurgerBar).getCategoryInventionString(), STR_ZOO_RESEARCH_GUEST_SERVICES);
    const auto sceneryItem = ResearchItem(Research::EntryType::scenery, 0, 0, ResearchCategory::sceneryGroup, 0);
    EXPECT_EQ(sceneryItem.getCategoryName(), STR_ZOO_RESEARCH_HABITATS);
    const auto species = AnimalResearchItem(
        context->GetObjectManager().GetLoadedObjectEntryIndex(ScriptedParkBuilder::kDefaultSpecies));
    EXPECT_EQ(species.getCategoryName(), STR_ZOO_RESEARCH_CATEGORY_ANIMALS);

    EXPECT_EQ(Sim::ResearchCategoryLabel(gameState(), ResearchCategory::transport), STR_ZOO_RESEARCH_TRANSPORT);
    EXPECT_EQ(Sim::ResearchCategoryLabel(gameState(), ResearchCategory::gentle), STR_ZOO_RESEARCH_FAMILY_RIDES);
    EXPECT_EQ(Sim::ResearchCategoryLabel(gameState(), ResearchCategory::shop), STR_ZOO_RESEARCH_GUEST_SERVICES);
    EXPECT_EQ(Sim::ResearchCategoryLabel(gameState(), ResearchCategory::sceneryGroup), STR_ZOO_RESEARCH_HABITATS);
    EXPECT_EQ(Sim::ResearchCategoryLabel(gameState(), ResearchCategory::module), STR_ZOO_RESEARCH_CATEGORY_ANIMALS);
}

TEST_F(ZooResearchCategory, TheAquariumIsResearchedUnderAnimals)
{
    buildPark(true);
    ScriptedParkBuilder aquarium(gameState(), *context, ScriptedParkBuilder::Mode::attach);
    ASSERT_TRUE(aquarium.loadObject(kAquarium).finish().success);
    const auto item = rideItem(kAquarium);

    EXPECT_EQ(Sim::EffectiveResearchCategory(gameState(), item), ResearchCategory::module);
    EXPECT_EQ(item.getCategoryName(), STR_ZOO_RESEARCH_ANIMAL_HOUSES) << "labelled with the houses (D-3821 amended)";
    EXPECT_EQ(item.getCategoryInventionString(), STR_ZOO_RESEARCH_NEW_ANIMALS);
    EXPECT_EQ(nextDesign({ rideItem(kBurgerBar), item }, EnumToFlag(ResearchCategory::module)), item)
        << "researching Animals researches the aquarium";
}

// D-3570: the New Ride window lists a ride under the tab NewRideTab names. The aquarium is researched under Animals,
// which has no tab, so it was invented yet listed nowhere. This pins the ride type's own category (shop); the Animal
// Houses tab is a UI-only split on top of it (D-3821, next test).
TEST_F(ZooResearchCategory, TheAquariumsRideTypeCategoryIsStillTheShopTab)
{
    buildPark(true);
    ScriptedParkBuilder aquarium(gameState(), *context, ScriptedParkBuilder::Mode::attach);
    ASSERT_TRUE(aquarium.loadObject(kAquarium).finish().success);

    EXPECT_EQ(Sim::NewRideTab(gameState(), RIDE_TYPE_AQUARIUM), ResearchCategory::shop);
}

// D-3821 (amended): the aquarium and the five exhibit houses get their own New Ride tab, a presentation split of the
// shop tab. Only the stalls stay on Shops; the houses are researched where they always were.
TEST_F(ZooResearchCategory, TheHousesListUnderTheAnimalHousesTabAndStallsStayOnShops)
{
    buildPark(true);
    ScriptedParkBuilder houses(gameState(), *context, ScriptedParkBuilder::Mode::attach);
    houses.loadObject(kAquarium);
    for (auto id : kHouses)
        houses.loadObject(id);
    ASSERT_TRUE(houses.finish().success);

    for (auto id : kHouses)
    {
        const auto entry = context->GetObjectManager().GetLoadedObjectEntryIndex(id);
        EXPECT_TRUE(Sim::ListsAsAnimalHouse(gameState(), entry)) << id;
    }
    // The aquarium is an animal house too (Evan, 2026-12-01: "i still see aquarium under guest services").
    const auto aquariumEntry = context->GetObjectManager().GetLoadedObjectEntryIndex(kAquarium);
    EXPECT_TRUE(Sim::ListsAsAnimalHouse(gameState(), aquariumEntry)) << kAquarium << " must not list under Guest Services";
    const auto stallEntry = context->GetObjectManager().GetLoadedObjectEntryIndex(kBurgerBar);
    EXPECT_FALSE(Sim::ListsAsAnimalHouse(gameState(), stallEntry)) << kBurgerBar << " stays on Shops";
    // The tab is a UI listing: research still files a house under the same category as before.
    EXPECT_EQ(Sim::EffectiveResearchCategory(gameState(), rideItem(kHouses[0])), ResearchCategory::module);
}

TEST_F(ZooResearchCategory, NoAnimalHousesTabInAnUpstreamPark)
{
    buildPark(false);
    ScriptedParkBuilder houses(gameState(), *context, ScriptedParkBuilder::Mode::attach);
    ASSERT_TRUE(houses.loadObject(kHouses[0]).finish().success);
    const auto entry = context->GetObjectManager().GetLoadedObjectEntryIndex(kHouses[0]);
    EXPECT_FALSE(Sim::ListsAsAnimalHouse(gameState(), entry));
}

TEST_F(ZooResearchCategory, HouseResearchItemsAreLabelledAnimalHouses)
{
    buildPark(true);
    ScriptedParkBuilder houses(gameState(), *context, ScriptedParkBuilder::Mode::attach);
    ASSERT_TRUE(houses.loadObject(kHouses[1]).loadObject(kAquarium).finish().success);
    EXPECT_EQ(rideItem(kHouses[1]).getCategoryName(), STR_ZOO_RESEARCH_ANIMAL_HOUSES);
    EXPECT_EQ(rideItem(kAquarium).getCategoryName(), STR_ZOO_RESEARCH_ANIMAL_HOUSES)
        << "the aquarium is an animal house like the exhibit houses";
    EXPECT_EQ(rideItem(kBurgerBar).getCategoryName(), STR_ZOO_RESEARCH_GUEST_SERVICES);
    EXPECT_EQ(
        nextDesign({ rideItem(kBurgerBar), rideItem(kHouses[1]) }, EnumToFlag(ResearchCategory::module)),
        rideItem(kHouses[1]))
        << "the Animals priority still researches houses";
}

TEST_F(ZooResearchCategory, EveryZooRideTypeIsListedUnderAShownNewRideTab)
{
    buildPark(true);
    const auto tabs = Sim::VisibleNewRideTabs(Sim::RidesHidden(gameState()));
    ASSERT_FALSE(tabs.empty());
    for (ride_type_t type = 0; type < RIDE_TYPE_COUNT; type++)
    {
        if (!IsZooRideType(type) || GetRideTypeDescriptor(type).Category == RideCategory::none)
            continue;
        const auto tab = Sim::NewRideTab(gameState(), type);
        ASSERT_TRUE(tab.has_value()) << "ride type " << type;
        EXPECT_NE(std::find(tabs.begin(), tabs.end(), *tab), tabs.end()) << "ride type " << type << " has no tab";
    }
}

// D-3570: the window walks kNewRideTypeViewOrder, so a ride type left out of it is never offered, however it is
// researched. The aquarium was.
TEST_F(ZooResearchCategory, EveryZooRideTypeIsInTheNewRideViewOrder)
{
    for (ride_type_t type = 0; type < RIDE_TYPE_COUNT; type++)
    {
        if (!IsZooRideType(type) || GetRideTypeDescriptor(type).Category == RideCategory::none)
            continue;
        EXPECT_NE(std::count(std::begin(kNewRideTypeViewOrder), std::end(kNewRideTypeViewOrder), type), 0)
            << "ride type " << type << " is never listed";
    }
}

TEST_F(ZooResearchCategory, FamilyRidesStayUnderTheirRemappedTab)
{
    buildPark(true);
    EXPECT_EQ(Sim::NewRideTab(gameState(), RIDE_TYPE_JUNIOR_ROLLER_COASTER), ResearchCategory::gentle);
    EXPECT_EQ(Sim::NewRideTab(gameState(), RIDE_TYPE_BOAT_HIRE), ResearchCategory::gentle);
    EXPECT_EQ(Sim::NewRideTab(gameState(), RIDE_TYPE_MONORAIL), ResearchCategory::transport);
    EXPECT_EQ(Sim::NewRideTab(gameState(), RIDE_TYPE_FOOD_STALL), ResearchCategory::shop);
}

TEST_F(ZooResearchCategory, UpstreamParkKeepsUpstreamNamesAndCategories)
{
    buildPark(false);
    EXPECT_EQ(rideItem(kMonorail).getCategoryName(), STR_RESEARCH_CATEGORY_TRANSPORT);
    EXPECT_EQ(rideItem(kJuniorCoaster).getCategoryName(), STR_RESEARCH_CATEGORY_ROLLERCOASTER);
    EXPECT_EQ(rideItem(kBoatHire).getCategoryName(), STR_RESEARCH_CATEGORY_WATER);
    EXPECT_EQ(rideItem(kBurgerBar).getCategoryInventionString(), STR_RESEARCH_NEW_SHOPS_AND_STALLS);
    EXPECT_EQ(Sim::EffectiveResearchCategory(gameState(), rideItem(kJuniorCoaster)), ResearchCategory::rollercoaster);
    EXPECT_EQ(Sim::ResearchCategoryLabel(gameState(), ResearchCategory::gentle), STR_RESEARCH_NEW_GENTLE_RIDES);
}

// D-2802: with only Family rides prioritised, the junior coaster (saved as a roller coaster) is researched first,
// and its saved category is still the roller coaster after a save and load.
TEST_F(ZooResearchCategory, FamilyRidesPriorityResearchesTheJuniorCoaster)
{
    buildPark(true);
    const auto monorail = rideItem(kMonorail);
    const auto junior = rideItem(kJuniorCoaster);
    ASSERT_EQ(junior.category, ResearchCategory::rollercoaster);
    EXPECT_EQ(Sim::EffectiveResearchCategory(gameState(), junior), ResearchCategory::gentle);

    const auto next = nextDesign({ monorail, junior }, EnumToFlag(ResearchCategory::gentle));
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->entryIndex, junior.entryIndex) << "the monorail leads the list but is not prioritised";

    gameState().researchItemsUninvented = { monorail, junior };
    ResearchUpdateUncompletedTypes();
    EXPECT_NE(gameState().researchUncompletedCategories & EnumToFlag(ResearchCategory::gentle), 0)
        << "the Family rides checkbox is enabled while the junior coaster is uninvented";
    EXPECT_EQ(gameState().researchUncompletedCategories & EnumToFlag(ResearchCategory::rollercoaster), 0);

    ASSERT_TRUE(saveAndReload());
    const auto& list = gameState().researchItemsUninvented;
    const auto it = std::find_if(list.begin(), list.end(), [&](const ResearchItem& item) {
        return item.type == Research::EntryType::ride && item.entryIndex == junior.entryIndex;
    });
    ASSERT_NE(it, list.end());
    EXPECT_EQ(it->category, ResearchCategory::rollercoaster) << "the saved category is never rewritten";
}

// D-2803: the research window's priority rows. A zoo park shows its five zoo categories, Animals (bit 7) included;
// an upstream park shows upstream's seven and no Animals row.
TEST_F(ZooResearchCategory, PriorityRowsIncludeAnimalsInAZooPark)
{
    using RC = ResearchCategory;
    const std::vector<RC> upstream = { RC::transport, RC::gentle, RC::rollercoaster, RC::thrill,
                                       RC::water,     RC::shop,   RC::sceneryGroup };
    EXPECT_EQ(Sim::ResearchPriorityRows(false, false), upstream);
    auto withAnimals = upstream;
    withAnimals.push_back(RC::module);
    EXPECT_EQ(Sim::ResearchPriorityRows(false, true), withAnimals) << "a zoo park with rides switched on";
    EXPECT_EQ(
        Sim::ResearchPriorityRows(true, true),
        (std::vector<RC>{ RC::transport, RC::gentle, RC::shop, RC::sceneryGroup, RC::module }));
}
