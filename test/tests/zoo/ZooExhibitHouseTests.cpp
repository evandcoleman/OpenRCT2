/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M26 (D-3731..D-3733): an exhibit house is an aquarium ride whose object names a theme. The theme fixes which display
// kinds the house may hold; the rules, ratings and guest visits are the aquarium's, whatever the theme.

#include "ZooAquariumFixture.h"

#include <filesystem>
#include <fstream>
#include <optional>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/ride/RideSetStatusAction.h>
#include <openrct2/actions/ride/RideSetVehicleAction.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/Guest.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/ride/RideEntry.h>
#include <openrct2/zoo/aquarium/AquariumCare.h>
#include <openrct2/zoo/aquarium/AquariumRide.h>
#include <openrct2/zoo/aquarium/AquariumRules.h>
#include <openrct2/zoo/aquarium/AquariumView.h>
#include <openrct2/zoo/aquarium/HouseTheme.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    constexpr std::string_view kCrocodile = "zoo.animal.nile_crocodile";
    constexpr std::string_view kTortoise = "zoo.animal.giant_tortoise";
    constexpr std::string_view kReptileHouse = "zoo.ride.house_reptile";
    constexpr uint32_t kVisitLimit = 10000;
    constexpr uint32_t kRatingsPassTicks = 64;

    struct ThemeObject
    {
        std::string_view id;
        HouseTheme theme;
        std::string_view name;
    };
    constexpr ThemeObject kThemeObjects[] = {
        { "zoo.ride.house_reptile", HouseTheme::reptile, "Reptile House" },
        { "zoo.ride.house_bird", HouseTheme::bird, "Bird House" },
        { "zoo.ride.house_nocturnal", HouseTheme::nocturnal, "Nocturnal House" },
        { "zoo.ride.house_small_mammal", HouseTheme::smallMammal, "Small Mammal House" },
        { "zoo.ride.house_jungle", HouseTheme::jungle, "Jungle House" },
    };

    template<typename Mutate>
    std::unique_ptr<Object> LoadMutatedHouse(const std::string& name, Mutate mutate)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(kReptileHouse));
        mutate(root);
        const auto dir = std::filesystem::temp_directory_path() / ("zoo-house-object-" + name);
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        return object;
    }
} // namespace

// D-3732: the display kinds each theme holds, in the order its window lists them.
TEST(ZooHouseTheme, EachThemeHoldsItsKinds)
{
    using K = DisplayKind;
    const auto kindsOf = [](HouseTheme theme) {
        const auto kinds = DisplayKindsOf(theme);
        return std::vector<DisplayKind>(kinds.begin(), kinds.end());
    };
    EXPECT_EQ(kindsOf(HouseTheme::aquarium), (std::vector<K>{ K::reef, K::jellyfish, K::sharkTunnel, K::octopusDen }));
    EXPECT_EQ(kindsOf(HouseTheme::reptile), (std::vector<K>{ K::terrarium, K::habitatCase }));
    EXPECT_EQ(kindsOf(HouseTheme::bird), (std::vector<K>{ K::aviaryRoom, K::habitatCase }));
    EXPECT_EQ(kindsOf(HouseTheme::nocturnal), (std::vector<K>{ K::nocturnalCase, K::terrarium }));
    EXPECT_EQ(kindsOf(HouseTheme::smallMammal), (std::vector<K>{ K::habitatCase, K::nocturnalCase }));
    EXPECT_EQ(kindsOf(HouseTheme::jungle), (std::vector<K>{ K::habitatCase, K::terrarium, K::aviaryRoom }));
    for (uint8_t i = 0; i < kHouseThemeCount; i++)
    {
        const auto theme = static_cast<HouseTheme>(i);
        EXPECT_EQ(HouseThemeFromName(HouseThemeName(theme)), theme);
        EXPECT_FALSE(ThemeAllows(theme, DisplayKind::count));
    }
    EXPECT_FALSE(ThemeAllows(HouseTheme::reptile, DisplayKind::reef));
}

TEST(ZooHouseTheme, TheAddMenuListsTheThemesKindsInOrder)
{
    const auto view = BuildAquariumView(nullptr, {}, {}, DisplayKindsOf(HouseTheme::bird));

    ASSERT_EQ(view.addOptions.size(), 2u);
    EXPECT_EQ(view.addOptions[0].kind, DisplayKind::aviaryRoom);
    EXPECT_EQ(view.addOptions[1].kind, DisplayKind::habitatCase);
    EXPECT_EQ(BuildAquariumView(nullptr, {}, {}).addOptions.size(), 4u) << "an aquarium still lists its four tanks";
}

class ZooExhibitHouse : public ZooAquariumFixture
{
protected:
    void buildHouse(std::string_view object)
    {
        houseObject = object;
        build();
    }

    SpeciesLookup species()
    {
        auto& objects = context->GetObjectManager();
        return [&objects](ObjectEntryIndex index) { return objects.GetLoadedObject<AnimalObject>(index); };
    }

    StringId messageIdOf(const GameActions::Result& result)
    {
        return std::holds_alternative<StringId>(result.errorMessage) ? std::get<StringId>(result.errorMessage) : kStringIdNone;
    }
};

TEST_F(ZooExhibitHouse, TheThemeComesFromTheRideObject)
{
    for (const auto& object : kThemeObjects)
    {
        SCOPED_TRACE(std::string(object.id));
        buildHouse(object.id);
        if (HasFatalFailure())
            return;
        const auto* house = GetRide(ride);
        ASSERT_NE(house, nullptr);
        EXPECT_EQ(HouseThemeOf(*house), object.theme);
    }
}

// The icons a house object carries follow the theme's kind list (D-3732), not the DisplayKind enum: a nocturnal house
// lists its nocturnal case first although the terrarium has the smaller enum value.
TEST_F(ZooExhibitHouse, ADisplayIconIsFoundByItsPositionInTheThemesKindList)
{
    buildHouse("zoo.ride.house_nocturnal");
    if (HasFatalFailure())
        return;
    const auto* house = GetRide(ride);
    ASSERT_NE(house, nullptr);
    EXPECT_EQ(HouseDisplayKindPosition(*house, DisplayKind::nocturnalCase), std::optional<size_t>(0));
    EXPECT_EQ(HouseDisplayKindPosition(*house, DisplayKind::terrarium), std::optional<size_t>(1));
    EXPECT_EQ(HouseDisplayKindPosition(*house, DisplayKind::reef), std::nullopt) << "a kind the house lacks has no icon";
}

TEST_F(ZooExhibitHouse, TheJungleHouseListsItsKindsHabitatCaseFirst)
{
    buildHouse("zoo.ride.house_jungle");
    if (HasFatalFailure())
        return;
    const auto* house = GetRide(ride);
    ASSERT_NE(house, nullptr);
    EXPECT_EQ(HouseDisplayKindPosition(*house, DisplayKind::habitatCase), std::optional<size_t>(0));
    EXPECT_EQ(HouseDisplayKindPosition(*house, DisplayKind::terrarium), std::optional<size_t>(1));
    EXPECT_EQ(HouseDisplayKindPosition(*house, DisplayKind::aviaryRoom), std::optional<size_t>(2));
}

TEST_F(ZooExhibitHouse, AnAquariumObjectWithoutABlockIsTheAquariumTheme)
{
    build();

    const auto* house = GetRide(ride);
    ASSERT_NE(house, nullptr);
    EXPECT_EQ(HouseThemeOf(*house), HouseTheme::aquarium);
}

TEST_F(ZooExhibitHouse, EveryThemeIsAnAquariumRideType)
{
    for (const auto& object : kThemeObjects)
    {
        SCOPED_TRACE(std::string(object.id));
        buildHouse(object.id);
        if (HasFatalFailure())
            return;
        const auto* house = GetRide(ride);
        ASSERT_NE(house, nullptr);
        EXPECT_EQ(house->type, RIDE_TYPE_AQUARIUM);
        EXPECT_EQ(GetAquarium(ride), house) << "the aquarium rules must see the house";
    }
}

TEST_F(ZooExhibitHouse, AHouseIsNamedAndListedAfterItsObject)
{
    for (const auto& object : kThemeObjects)
    {
        SCOPED_TRACE(std::string(object.id));
        buildHouse(object.id);
        if (HasFatalFailure())
            return;
        const auto* house = GetRide(ride);
        ASSERT_NE(house, nullptr);
        EXPECT_EQ(house->getName().substr(0, object.name.size()), object.name);
        // Listed separately: its naming is the object's, not the ride type's.
        const auto* entry = house->getRideEntry();
        ASSERT_NE(entry, nullptr);
        EXPECT_EQ(house->getTypeNaming().Name, entry->naming.Name);
    }

    houseObject = kAquariumObjectId;
    build();
    EXPECT_EQ(GetRide(ride)->getName().substr(0, 8), "Aquarium") << "an existing aquarium keeps its name";
}

TEST_F(ZooExhibitHouse, AZooHouseBlockThatNamesAForeignDisplayKindIsRefused)
{
    const auto unknownTheme = LoadMutatedHouse("theme", [](json_t& root) {
        root["properties"]["zooHouse"]["theme"] = "castle";
    });
    const auto foreignKind = LoadMutatedHouse("kind", [](json_t& root) {
        root["properties"]["zooHouse"]["displays"] = json_t::array({ "terrarium", "reef" });
    });
    const auto valid = LoadMutatedHouse("valid", [](json_t&) {});

    EXPECT_EQ(unknownTheme, nullptr);
    EXPECT_EQ(foreignKind, nullptr) << "a reptile house cannot name a reef tank";
    EXPECT_NE(valid, nullptr);
}

TEST_F(ZooExhibitHouse, AddingADisplayTheThemeRefusesIsRefused)
{
    extraSpecies = { kCrocodile, kTortoise };
    buildHouse(kReptileHouse);
    ASSERT_FALSE(HasFatalFailure());

    const auto reef = addTank(DisplayKind::reef);
    const auto aviary = addTank(DisplayKind::aviaryRoom);

    EXPECT_NE(reef.error, GameActions::Status::ok);
    EXPECT_EQ(messageIdOf(reef), STR_ZOO_DISPLAY_NOT_FOR_HOUSE);
    EXPECT_NE(aviary.error, GameActions::Status::ok);
    EXPECT_EQ(addTank(DisplayKind::terrarium).error, GameActions::Status::ok);
    EXPECT_EQ(addTank(DisplayKind::habitatCase).error, GameActions::Status::ok);
    ASSERT_NE(record(), nullptr);
    EXPECT_EQ(record()->tanks.size(), 2u) << "the refused displays were not added";
}

TEST_F(ZooExhibitHouse, AnAquariumRefusesTheOtherThemesDisplays)
{
    build();

    EXPECT_NE(addTank(DisplayKind::terrarium).error, GameActions::Status::ok);
    EXPECT_NE(addTank(DisplayKind::habitatCase).error, GameActions::Status::ok);
    EXPECT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
}

TEST_F(ZooExhibitHouse, StockingASpeciesWithoutTheKindIsRefused)
{
    extraSpecies = { kCrocodile, kTortoise };
    buildHouse(kReptileHouse);
    ASSERT_FALSE(HasFatalFailure());
    ASSERT_EQ(addTank(DisplayKind::terrarium).error, GameActions::Status::ok);
    ASSERT_EQ(addTank(DisplayKind::habitatCase).error, GameActions::Status::ok);

    const auto fish = stock(0, kClownfish, 2);
    const auto croc = stock(1, kCrocodile, 1);
    const auto fine = stock(0, kCrocodile, 1);

    EXPECT_NE(fish.error, GameActions::Status::ok) << "a reef species does not live in a terrarium";
    EXPECT_EQ(messageIdOf(fish), STR_ZOO_WRONG_TANK_KIND);
    EXPECT_NE(croc.error, GameActions::Status::ok) << "the crocodile's display block names terrariums only";
    EXPECT_EQ(messageIdOf(croc), STR_ZOO_WRONG_TANK_KIND);
    EXPECT_EQ(fine.error, GameActions::Status::ok);
    EXPECT_EQ(countIn(0, kCrocodile), 1u);
}

TEST_F(ZooExhibitHouse, AReptileHouseRunsADayLikeAnAquarium)
{
    extraSpecies = { kCrocodile, kTortoise };
    houseObject = kReptileHouse;
    const auto built = buildAquarium(0, 1);
    ASSERT_TRUE(built.success) << built.error;
    ASSERT_NE(aquarium(built), nullptr);
    ride = aquarium(built)->id;
    const auto rider = built.riders.front();
    gameState().park.cash = kTestCash;
    ASSERT_EQ(addTank(DisplayKind::terrarium).error, GameActions::Status::ok);
    ASSERT_EQ(addTank(DisplayKind::habitatCase).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kCrocodile, 1).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kTortoise, 1).error, GameActions::Status::ok);
    const auto distinct = DistinctSpecies(*record());
    ASSERT_EQ(distinct, 2u);

    // Visits and the cycle: the rider is out of sight for the aquarium's visit time and the visit is counted.
    uint32_t hiddenTicks = 0;
    for (uint32_t t = 0; t < kVisitLimit && record()->totals.visits == 0; t++)
    {
        tick(1);
        const auto* guest = gameState().entities.getEntity<Guest>(rider);
        if (guest != nullptr && guest->x == kLocationNull)
            hiddenTicks++;
    }
    ASSERT_EQ(record()->totals.visits, 1u) << "the visit never ended";
    EXPECT_GE(hiddenTicks, VisitTicks(static_cast<uint32_t>(record()->tanks.size()), distinct));
    // Donations: a free house, so the guest gives.
    EXPECT_GT(record()->totals.donations, 0);

    // Welfare and the rating follow the stocked display, as in the aquarium.
    tick(kRatingsPassTicks);
    const auto welfare = TankWelfare(record()->tanks[0], TankSpeciesFrom(species()));
    ASSERT_TRUE(welfare.has_value());
    EXPECT_EQ(GetRide(ride)->ratings.excitement, Excitement(2, distinct, false, *welfare));

    // A day's decay is the aquarium's, by the display's kind and load.
    const auto before = record()->tanks[0];
    const auto load = TankLoad(before, TankSpeciesFrom(species()));
    tickDays(1);
    EXPECT_EQ(record()->tanks[0].water, Decayed(before.water, DailyWaterDecay(DisplayKind::terrarium, load)));
    EXPECT_EQ(record()->tanks[0].food, Decayed(before.food, DailyFoodDecay(load)));
}

// M26 review P1: swapping a house's object in play must not strand displays the new theme refuses (the park would
// fail to load).
class ZooHouseSwap : public ZooExhibitHouse
{
protected:
    // A closed house of `object` holding `kinds`, with the other house objects loaded and open to a swap.
    void buildClosedHouse(std::string_view object, std::initializer_list<DisplayKind> kinds)
    {
        houseObject = object;
        buildHouse(object);
        ASSERT_FALSE(HasFatalFailure());
        for (const auto kind : kinds)
            ASSERT_EQ(addTank(kind).error, GameActions::Status::ok);
        auto& objects = context->GetObjectManager();
        for (const auto& theme : kThemeObjects)
            ASSERT_NE(objects.LoadObject(theme.id), nullptr);
        ASSERT_NE(objects.LoadObject(kAquariumObjectId), nullptr);
        gameState().cheats.ignoreResearchStatus = true;
        ASSERT_EQ(run(GameActions::RideSetStatusAction(ride, RideStatus::closed)).error, GameActions::Status::ok);
    }

    GameActions::Result swapTo(std::string_view object)
    {
        return run(GameActions::RideSetVehicleAction(
            ride, GameActions::RideSetVehicleType::rideEntry, loadedRideIndex(object), 0));
    }

    uint16_t loadedRideIndex(std::string_view object)
    {
        return static_cast<uint16_t>(loadedIndex(object));
    }
};

TEST_F(ZooHouseSwap, AnObjectWhoseThemeDoesNotCoverTheDisplaysIsRefused)
{
    buildClosedHouse("zoo.ride.house_reptile", { DisplayKind::terrarium, DisplayKind::habitatCase });
    ASSERT_FALSE(HasFatalFailure());

    const auto toBird = swapTo("zoo.ride.house_bird");
    const auto toAquarium = swapTo(kAquariumObjectId);

    EXPECT_NE(toBird.error, GameActions::Status::ok) << "a bird house has no terrarium";
    EXPECT_EQ(messageIdOf(toBird), STR_ZOO_HOUSE_CANT_HOLD_DISPLAYS);
    EXPECT_NE(toAquarium.error, GameActions::Status::ok);
    EXPECT_EQ(HouseThemeOf(*GetRide(ride)), HouseTheme::reptile) << "the refused swap changed nothing";
}

TEST_F(ZooHouseSwap, AnObjectThatCoversEveryDisplayIsAllowed)
{
    buildClosedHouse("zoo.ride.house_reptile", { DisplayKind::terrarium, DisplayKind::habitatCase });
    ASSERT_FALSE(HasFatalFailure());

    const auto toJungle = swapTo("zoo.ride.house_jungle");

    EXPECT_EQ(toJungle.error, GameActions::Status::ok);
    EXPECT_EQ(HouseThemeOf(*GetRide(ride)), HouseTheme::jungle);
    EXPECT_EQ(record()->tanks.size(), 2u);
}

TEST_F(ZooHouseSwap, AHouseWithNoDisplaysMayTakeAnyTheme)
{
    buildClosedHouse("zoo.ride.house_reptile", {});
    ASSERT_FALSE(HasFatalFailure());

    EXPECT_EQ(swapTo("zoo.ride.house_bird").error, GameActions::Status::ok);
}

TEST_F(ZooHouseSwap, AnAquariumWithATankRefusesAReptileObject)
{
    buildClosedHouse(kAquariumObjectId, { DisplayKind::reef });
    ASSERT_FALSE(HasFatalFailure());

    EXPECT_NE(swapTo("zoo.ride.house_reptile").error, GameActions::Status::ok);
}

// M26 capture bug: a house display never takes more load than its capacity. The stock action refuses the animal that
// would pass it (the same CanStock rule the aquarium's tanks use), and the count stays where it was.
TEST_F(ZooExhibitHouse, StockingPastADisplaysCapacityIsRefused)
{
    extraSpecies = { kCrocodile, kTortoise };
    buildHouse(kReptileHouse);
    ASSERT_FALSE(HasFatalFailure());
    ASSERT_EQ(addTank(DisplayKind::terrarium).error, GameActions::Status::ok);
    const auto capacity = GetTankSpec(DisplayKind::terrarium).capacity;
    const auto* croc = species()(context->GetObjectManager().GetLoadedObjectEntryIndex(kCrocodile));
    const auto* tortoise = species()(context->GetObjectManager().GetLoadedObjectEntryIndex(kTortoise));
    ASSERT_NE(croc, nullptr);
    ASSERT_NE(tortoise, nullptr);
    const auto crocSize = croc->getSpecies().display->size;
    const auto tortoiseSize = tortoise->getSpecies().display->size;
    // A crocodile and tortoises until one more tortoise would pass the capacity.
    ASSERT_GT(crocSize + 2 * tortoiseSize, capacity) << "the data no longer overfills a terrarium with these three";
    ASSERT_LE(crocSize + tortoiseSize, capacity);
    ASSERT_EQ(stock(0, kCrocodile, 1).error, GameActions::Status::ok);
    ASSERT_EQ(stock(0, kTortoise, 1).error, GameActions::Status::ok);

    const auto over = stock(0, kTortoise, 1);

    EXPECT_NE(over.error, GameActions::Status::ok);
    EXPECT_EQ(messageIdOf(over), STR_ZOO_TANK_FULL);
    EXPECT_EQ(countIn(0, kTortoise), 1u);
}

// The data half of the same bug: every species with a display block fits, alone and in its smallest group, at least one
// display of each kind its block allows, at that kind's temperature. A species that could never be stocked where its
// block says it lives is a data error.
TEST(ZooHouseSpecies, EveryDisplaySpeciesFitsEveryKindItAllows)
{
    size_t checked = 0;
    for (const auto& entry : std::filesystem::directory_iterator(std::string(ZOO_SOURCE_DATA_DIR) + "/objects"))
    {
        const auto file = entry.path() / "object.json";
        if (!std::filesystem::exists(file) || entry.path().filename().string().rfind("zoo.animal.", 0) != 0)
            continue;
        const auto object = Json::ReadFromFile(file.string());
        const auto& properties = object.at("properties");
        const auto* block = properties.contains("display") ? &properties.at("display")
                                                            : (properties.contains("aquarium") ? &properties.at("aquarium") : nullptr);
        if (block == nullptr)
            continue;
        SCOPED_TRACE(entry.path().filename().string());
        DisplaySpeciesTraits traits;
        for (const auto& name : block->at(block->contains("kinds") ? "kinds" : "tankKinds"))
            traits.kinds |= DisplayKindBit(*DisplayKindFromName(name.get<std::string>()));
        for (const auto& name : block->at("temperature"))
            traits.temperature |= TemperatureBit(*WaterTemperatureFromName(name.get<std::string>()));
        traits.size = block->at("size").get<uint8_t>();
        const auto group = block->contains("groupMin") ? block->at("groupMin").get<uint32_t>() : 1u;
        for (size_t kind = 0; kind < kDisplayKindCount; kind++)
        {
            if ((traits.kinds & DisplayKindBit(static_cast<DisplayKind>(kind))) == 0)
                continue;
            SCOPED_TRACE(std::string(DisplayKindName(static_cast<DisplayKind>(kind))));
            EXPECT_EQ(CanStock(static_cast<DisplayKind>(kind), 0, 0, traits, group), StockRefusal::none)
                << "its smallest group does not fit an empty display of this kind";
            checked++;
        }
    }
    EXPECT_GE(checked, 10u) << "the species blocks were not found";
}
