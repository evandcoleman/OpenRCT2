/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M27 (D-3750..D-3753): `properties.displayOnly` makes any species with a `display` block display-only, as the legacy
// `aquarium` block does for the tank species. The reptile and bird houses' sixteen species use it: they are refused
// everywhere a tank species is, fit every kind they allow, and are researched after their house theme. M28 (D-3760..)
// adds the jungle, small mammal and nocturnal houses' twenty-one.

#include "ZooAquariumFixture.h"
#include "ZooExhibitFixture.h"
#include "ZooTestData.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/ObjectList.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideEntry.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/aquarium/AquariumRide.h>
#include <openrct2/zoo/aquarium/AquariumView.h>
#include <openrct2/zoo/aquarium/HouseTheme.h>
#include <openrct2/zoo/enclosure/PlacementCheck.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMoonJelly = "zoo.animal.moon_jelly";
    constexpr std::string_view kCapybara = "zoo.animal.capybara";

    const AnimalSpecies& SpeciesOf(const std::unique_ptr<Object>& object)
    {
        return static_cast<const AnimalObject*>(object.get())->getSpecies();
    }

    std::unique_ptr<Object> LoadCommitted(std::string_view id, bool images = false)
    {
        return ObjectFactory::CreateObjectFromJsonFile(CommittedObjectJsonPath(id), images);
    }

    template<typename Mutate>
    std::unique_ptr<Object> LoadMutated(std::string_view id, const std::string& name, Mutate mutate)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(id));
        mutate(root);
        const auto dir = std::filesystem::temp_directory_path() / ("zoo-display-only-" + name);
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        return object;
    }

    json_t DisplayBlock()
    {
        return json_t{ { "kinds", json_t::array({ "terrarium" }) },
                       { "size", 3 },
                       { "temperature", json_t::array({ "tropical" }) },
                       { "groupMin", 2 },
                       { "maxPerDisplay", 4 },
                       { "icon", 0 } };
    }

    // The batch (D-3750), the kinds each species lives in, and the house theme that shows it.
    struct BatchSpecies
    {
        std::string_view id;
        DisplayKindSet kinds;
        HouseTheme theme;
        // A species may be shown by a second theme's houses (the naked mole-rat's nocturnal case stands in the Mouse House
        // and in World of Darkness); `theme` is where it is researched.
        std::optional<HouseTheme> alsoIn{};
    };
    constexpr DisplayKindSet kTerrarium = DisplayKindBit(DisplayKind::terrarium);
    constexpr DisplayKindSet kHabitatCase = DisplayKindBit(DisplayKind::habitatCase);
    constexpr DisplayKindSet kAviaryRoom = DisplayKindBit(DisplayKind::aviaryRoom);
    constexpr DisplayKindSet kNocturnalCase = DisplayKindBit(DisplayKind::nocturnalCase);
    // Species with a display block that are not display-only: the five walking species that also stand in houses.
    constexpr size_t kWalkingDisplaySpeciesCount = 6;
    constexpr BatchSpecies kBatch[] = {
        { "zoo.animal.green_anaconda", kTerrarium, HouseTheme::reptile },
        { "zoo.animal.king_cobra", kTerrarium, HouseTheme::reptile },
        { "zoo.animal.blue_iguana", kTerrarium | kHabitatCase, HouseTheme::reptile },
        { "zoo.animal.fly_river_turtle", kTerrarium, HouseTheme::reptile },
        { "zoo.animal.eastern_hellbender", kHabitatCase, HouseTheme::reptile },
        { "zoo.animal.poison_dart_frog", kTerrarium, HouseTheme::reptile },
        { "zoo.animal.komodo_dragon", kTerrarium, HouseTheme::reptile },
        { "zoo.animal.andean_cock_of_the_rock", kAviaryRoom, HouseTheme::bird },
        { "zoo.animal.nicobar_pigeon", kAviaryRoom, HouseTheme::bird },
        { "zoo.animal.lettered_aracari", kAviaryRoom, HouseTheme::bird },
        { "zoo.animal.white_throated_bee_eater", kAviaryRoom, HouseTheme::bird },
        { "zoo.animal.maleo", kAviaryRoom, HouseTheme::bird },
        { "zoo.animal.inca_tern", kHabitatCase, HouseTheme::bird },
        { "zoo.animal.tufted_puffin", kHabitatCase, HouseTheme::bird },
        { "zoo.animal.roseate_spoonbill", kAviaryRoom, HouseTheme::bird },
        { "zoo.animal.scarlet_ibis", kAviaryRoom, HouseTheme::bird },
        // M28 (D-3760..): jungle (Madagascar!, JungleWorld), small mammal (Mouse House) and nocturnal (World of Darkness).
        { "zoo.animal.red_ruffed_lemur", kTerrarium | kHabitatCase, HouseTheme::jungle },
        { "zoo.animal.coquerels_sifaka", kTerrarium | kHabitatCase, HouseTheme::jungle },
        { "zoo.animal.fosa", kTerrarium, HouseTheme::jungle },
        { "zoo.animal.radiated_tortoise", kTerrarium | kHabitatCase, HouseTheme::jungle },
        { "zoo.animal.panther_chameleon", kTerrarium, HouseTheme::jungle },
        { "zoo.animal.white_cheeked_gibbon", kTerrarium, HouseTheme::jungle },
        { "zoo.animal.ebony_langur", kTerrarium, HouseTheme::jungle },
        { "zoo.animal.malayan_tapir", kTerrarium, HouseTheme::jungle },
        { "zoo.animal.indian_gharial", kTerrarium, HouseTheme::jungle },
        { "zoo.animal.matschies_tree_kangaroo", kTerrarium, HouseTheme::jungle },
        { "zoo.animal.rodrigues_fruit_bat", kAviaryRoom, HouseTheme::jungle },
        { "zoo.animal.giant_elephant_shrew", kHabitatCase | kNocturnalCase, HouseTheme::smallMammal },
        { "zoo.animal.giant_cloud_rat", kNocturnalCase, HouseTheme::smallMammal },
        { "zoo.animal.chinchilla", kHabitatCase, HouseTheme::smallMammal },
        { "zoo.animal.naked_mole_rat", kNocturnalCase, HouseTheme::smallMammal, HouseTheme::nocturnal },
        { "zoo.animal.aye_aye", kNocturnalCase, HouseTheme::nocturnal },
        { "zoo.animal.slow_loris", kNocturnalCase, HouseTheme::nocturnal },
        { "zoo.animal.common_vampire_bat", kNocturnalCase, HouseTheme::nocturnal },
        { "zoo.animal.egyptian_fruit_bat", kNocturnalCase, HouseTheme::nocturnal },
        { "zoo.animal.sand_cat", kNocturnalCase | kTerrarium, HouseTheme::nocturnal },
        { "zoo.animal.two_toed_sloth", kNocturnalCase | kTerrarium, HouseTheme::nocturnal },
    };

    // The house object that shows a theme, as the ride objects name it.
    std::string_view HouseObjectOf(HouseTheme theme)
    {
        switch (theme)
        {
            case HouseTheme::reptile:
                return "zoo.ride.house_reptile";
            case HouseTheme::bird:
                return "zoo.ride.house_bird";
            case HouseTheme::nocturnal:
                return "zoo.ride.house_nocturnal";
            case HouseTheme::smallMammal:
                return "zoo.ride.house_small_mammal";
            case HouseTheme::jungle:
                return "zoo.ride.house_jungle";
            default:
                return {};
        }
    }

    // Whether any theme that shows `species` holds `kind`.
    bool ShownIn(const BatchSpecies& species, DisplayKind kind)
    {
        return ThemeAllows(species.theme, kind) || (species.alsoIn.has_value() && ThemeAllows(*species.alsoIn, kind));
    }

    // The balance bands of the existing display species (D-3405, D-3735): appeal 45..80, price £30..£3,000 in tenths.
    constexpr uint8_t kMinAppeal = 40;
    constexpr uint8_t kMaxAppealOfBatch = 85;
    constexpr money64 kMinPrice = 300;
    constexpr money64 kMaxPrice = 30000;

    std::vector<DisplayKind> KindsIn(DisplayKindSet set)
    {
        std::vector<DisplayKind> kinds;
        for (uint8_t i = 0; i < kDisplayKindCount; i++)
            if ((set & DisplayKindBit(static_cast<DisplayKind>(i))) != 0)
                kinds.push_back(static_cast<DisplayKind>(i));
        return kinds;
    }
} // namespace

class ZooDisplayOnlySpecies : public ZooExhibitFixture
{
protected:
    void expectEveryOneRefusedAt(const TileCoordsXY& tile);
};

TEST_F(ZooDisplayOnlySpecies, TheFlagMakesADisplayBlockSpeciesDisplayOnly)
{
    auto object = LoadMutated(kMoonJelly, "flag", [](json_t& root) {
        root["properties"].erase("aquarium");
        root["properties"]["displayOnly"] = true;
        root["properties"]["display"] = DisplayBlock();
    });

    ASSERT_NE(object, nullptr);
    const auto& species = SpeciesOf(object);
    EXPECT_TRUE(species.isDisplayOnly());
    ASSERT_TRUE(species.display.has_value());
    EXPECT_EQ(species.display->kinds, kTerrarium);
    EXPECT_EQ(species.habitat.exhibitKinds, std::vector<ExhibitKind>{ ExhibitKind::tank }) << "never a pen, water or aviary species";
}

TEST_F(ZooDisplayOnlySpecies, TheFlagNeedsADisplayBlock)
{
    EXPECT_EQ(LoadMutated(kMoonJelly, "no-block", [](json_t& root) {
        root["properties"].erase("aquarium");
        root["properties"]["displayOnly"] = true;
    }), nullptr);
    EXPECT_EQ(LoadMutated(kMoonJelly, "legacy-block", [](json_t& root) { root["properties"]["displayOnly"] = true; }), nullptr)
        << "the legacy aquarium block is display-only already and takes no flag";
}

TEST_F(ZooDisplayOnlySpecies, TheFlagMustBeABoolean)
{
    auto object = LoadMutated(kMoonJelly, "not-bool", [](json_t& root) {
        root["properties"].erase("aquarium");
        root["properties"]["display"] = DisplayBlock();
        root["properties"]["displayOnly"] = "yes";
    });

    EXPECT_EQ(object, nullptr);
}

TEST_F(ZooDisplayOnlySpecies, FalseLeavesAnEntitySpeciesAnEntity)
{
    auto object = LoadMutated(kCapybara, "false", [](json_t& root) {
        root["properties"]["displayOnly"] = false;
        root["properties"]["display"] = DisplayBlock();
    });

    ASSERT_NE(object, nullptr);
    EXPECT_FALSE(SpeciesOf(object).isDisplayOnly());
    EXPECT_GE(SpeciesOf(object).footprintX, 1);
}

TEST_F(ZooDisplayOnlySpecies, TheBatchLoadsAsDisplayOnlySpeciesWithAnIcon)
{
    size_t researched = 0;
    for (const auto& step : kHouseResearchOrder)
        researched += step.species.size();
    ASSERT_EQ(std::size(kBatch), researched) << "the batch and the research order list the same species";
    for (const auto& expected : kBatch)
    {
        SCOPED_TRACE(std::string(expected.id));
        auto object = LoadCommitted(expected.id, true);
        ASSERT_NE(object, nullptr);
        const auto& species = SpeciesOf(object);
        EXPECT_TRUE(species.isDisplayOnly());
        ASSERT_TRUE(species.display.has_value());
        EXPECT_EQ(species.display->kinds, expected.kinds);
        EXPECT_EQ(species.habitat.exhibitKinds, std::vector<ExhibitKind>{ ExhibitKind::tank });
        EXPECT_GE(object->GetImageTable().GetCount(), 1u) << "the icon";
        EXPECT_FALSE(static_cast<const AnimalObject*>(object.get())->getPlural().empty());
    }
}

TEST_F(ZooDisplayOnlySpecies, EverySpeciesAllowsOnlyKindsItsThemeHolds)
{
    for (const auto& expected : kBatch)
    {
        SCOPED_TRACE(std::string(expected.id));
        const auto object = LoadCommitted(expected.id);
        ASSERT_NE(object, nullptr);
        for (const auto kind : KindsIn(SpeciesOf(object).display->kinds))
            EXPECT_TRUE(ShownIn(expected, kind)) << DisplayKindName(kind);
    }
}

TEST_F(ZooDisplayOnlySpecies, EverySpeciesFitsEveryKindItAllows)
{
    for (const auto& expected : kBatch)
    {
        SCOPED_TRACE(std::string(expected.id));
        const auto object = LoadCommitted(expected.id);
        ASSERT_NE(object, nullptr);
        const auto& traits = *SpeciesOf(object).display;
        for (const auto kind : KindsIn(traits.kinds))
        {
            SCOPED_TRACE(std::string(DisplayKindName(kind)));
            EXPECT_NE(traits.temperature & TemperatureBit(GetTankSpec(kind).temperature), 0)
                << "its temperature bands include the kind's";
            // A starter group fits an empty display, and so does the most the species allows.
            EXPECT_EQ(CanStock(kind, 0, 0, traits, traits.groupMin), StockRefusal::none) << "its group";
            if (traits.maxPerDisplay > 0)
            {
                EXPECT_LE(traits.groupMin, traits.maxPerDisplay);
                EXPECT_EQ(CanStock(kind, 0, 0, traits, traits.maxPerDisplay), StockRefusal::none) << "its most";
            }
        }
    }
}

// Themes (D-3768): a species names the house themes it belongs in, and the Displays page lists those first.
TEST_F(ZooDisplayOnlySpecies, EveryDisplaySpeciesDeclaresAtLeastOneTheme)
{
    size_t checked = 0;
    for (const auto& entry : std::filesystem::directory_iterator(std::string(ZOO_SOURCE_DATA_DIR) + "/objects"))
    {
        const auto id = entry.path().filename().string();
        if (id.rfind("zoo.animal.", 0) != 0)
            continue;
        const auto root = Json::ReadFromFile(CommittedObjectJsonPath(id));
        const auto& properties = root.at("properties");
        if (!properties.contains("display") && !properties.contains("aquarium"))
            continue;
        SCOPED_TRACE(id);
        if (properties.contains("display"))
        {
            ASSERT_TRUE(properties["display"].contains("themes")) << "no `themes` in the display block";
            EXPECT_FALSE(properties["display"]["themes"].empty());
        }
        const auto object = LoadCommitted(id);
        ASSERT_NE(object, nullptr);
        EXPECT_NE(SpeciesOf(object).display->themes, 0);
        checked++;
    }
    EXPECT_EQ(checked, std::size(kBatch) + kTankSpeciesObjectIds.size() + kWalkingDisplaySpeciesCount);
}

TEST_F(ZooDisplayOnlySpecies, TheBatchNamesItsResearchTheme)
{
    for (const auto& expected : kBatch)
    {
        SCOPED_TRACE(std::string(expected.id));
        const auto object = LoadCommitted(expected.id);
        ASSERT_NE(object, nullptr);
        const auto& themes = SpeciesOf(object).display->themes;
        EXPECT_NE(themes & HouseThemeBit(expected.theme), 0);
        if (expected.alsoIn.has_value())
            EXPECT_NE(themes & HouseThemeBit(*expected.alsoIn), 0);
    }
}

TEST_F(ZooDisplayOnlySpecies, AnUnknownThemeIsRefusedAtLoad)
{
    const auto load = [](const std::string& name, json_t themes) {
        return LoadMutated(kMoonJelly, name, [&themes](json_t& root) {
            root["properties"].erase("aquarium");
            root["properties"]["displayOnly"] = true;
            auto block = DisplayBlock();
            block["themes"] = themes;
            root["properties"]["display"] = block;
        });
    };
    ASSERT_NE(load("themes-ok", json_t::array({ "reptile", "small_mammal" })), nullptr);
    EXPECT_EQ(load("themes-unknown", json_t::array({ "reptile", "swamp" })), nullptr);
    EXPECT_EQ(load("themes-empty", json_t::array()), nullptr);
    EXPECT_EQ(load("themes-not-list", json_t("reptile")), nullptr);
    EXPECT_EQ(load("themes-not-string", json_t::array({ 3 })), nullptr);
}

// A display-only species' icon is its own drawing, never a placeholder: S1 shipped copies of the moon jelly's icon until
// the M27 art merged, so a species whose icon is empty or shares its bytes with another species' icon is caught.
TEST_F(ZooDisplayOnlySpecies, EveryDisplayOnlySpeciesHasItsOwnIcon)
{
    const auto bytesOf = [](const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    std::map<std::string, std::string> ownerOfIcon;
    size_t displayOnly = 0;
    for (const auto& entry : std::filesystem::directory_iterator(std::string(ZOO_SOURCE_DATA_DIR) + "/objects"))
    {
        const auto id = entry.path().filename().string();
        if (id.rfind("zoo.animal.", 0) != 0)
            continue;
        const auto root = Json::ReadFromFile(CommittedObjectJsonPath(id));
        const auto& properties = root.at("properties");
        if (!properties.contains("aquarium") && !properties.value("displayOnly", false))
            continue;
        displayOnly++;
        SCOPED_TRACE(id);
        const auto& block = properties.contains("display") ? properties["display"] : properties["aquarium"];
        const auto icon = block.value("icon", 0u);
        ASSERT_LT(icon, root.at("images").size());
        const auto bytes = bytesOf(entry.path() / root.at("images")[icon].at("path").get<std::string>());
        ASSERT_FALSE(bytes.empty()) << "the icon file is missing or empty";
        const auto [owner, isNew] = ownerOfIcon.emplace(bytes, id);
        EXPECT_TRUE(isNew) << "the icon is byte for byte the same as " << owner->second << "'s: a placeholder";
    }
    EXPECT_EQ(displayOnly, std::size(kBatch) + kTankSpeciesObjectIds.size());
}

TEST_F(ZooDisplayOnlySpecies, BalanceStaysInsideTheExistingBands)
{
    for (const auto& expected : kBatch)
    {
        SCOPED_TRACE(std::string(expected.id));
        const auto object = LoadCommitted(expected.id);
        ASSERT_NE(object, nullptr);
        const auto& species = SpeciesOf(object);
        EXPECT_GE(species.appeal, kMinAppeal);
        EXPECT_LE(species.appeal, kMaxAppealOfBatch);
        EXPECT_GE(species.price, kMinPrice);
        EXPECT_LE(species.price, kMaxPrice);
        EXPECT_LE(species.display->size, kMaxTankSpeciesSize);
    }
}

TEST_F(ZooDisplayOnlySpecies, TheMapPlacementListLeavesThemOut)
{
    std::vector<std::unique_ptr<Object>> objects;
    objects.push_back(LoadCommitted(kCapybara));
    for (const auto& expected : kBatch)
        objects.push_back(LoadCommitted(expected.id));
    for (const auto& object : objects)
        ASSERT_NE(object, nullptr);
    const SpeciesLookup lookup = [&](ObjectEntryIndex index) -> const AnimalObject* {
        return index < objects.size() ? static_cast<const AnimalObject*>(objects[index].get()) : nullptr;
    };

    EXPECT_EQ(MapPlacementSpecies(objects.size(), lookup, [](ObjectEntryIndex) { return true; }), (std::vector<ObjectEntryIndex>{ 0 }));
}

// Each build makes a fresh park (and object list), so the species are loaded after it.
void ZooDisplayOnlySpecies::expectEveryOneRefusedAt(const TileCoordsXY& tile)
{
    for (const auto& expected : kBatch)
    {
        SCOPED_TRACE(std::string(expected.id));
        const auto species = loadSpeciesObject(expected.id);
        ASSERT_NE(species, kObjectEntryIndexNull);
        const AnimalPlaceAction action(tile.toCoordsXY(), species);
        const auto result = GameActions::Query(&action, gameState());
        EXPECT_NE(result.error, GameActions::Status::ok);
        EXPECT_EQ(std::get<StringId>(result.errorMessage), STR_ZOO_LIVES_IN_AQUARIUM);
    }
}

TEST_F(ZooDisplayOnlySpecies, EveryOneIsRefusedInAPenWithTheAquariumMessage)
{
    buildPen();
    expectEveryOneRefusedAt({ 5, 5 });
}

TEST_F(ZooDisplayOnlySpecies, EveryOneIsRefusedInAWaterExhibit)
{
    buildWaterExhibit();
    expectEveryOneRefusedAt({ 5, 4 });
}

TEST_F(ZooDisplayOnlySpecies, EveryOneIsRefusedInAnAviary)
{
    buildAviary();
    expectEveryOneRefusedAt({ 7, 6 });
}

class ZooDisplayOnlyHouse : public ZooAquariumFixture
{
protected:
    void buildHouse(std::string_view object)
    {
        houseObject = object;
        build();
    }

    StringId messageIdOf(const GameActions::Result& result)
    {
        return std::holds_alternative<StringId>(result.errorMessage) ? std::get<StringId>(result.errorMessage) : kStringIdNone;
    }
};

// Each theme's houses hold their own kinds: the species stocks in every one of them its `kinds` names and is refused
// (with the wrong-kind message) in the others, and a kind the house does not hold is not tried at all.
TEST_F(ZooDisplayOnlyHouse, EverySpeciesIsStockedInEachKindItAllowsAndRefusedInOthers)
{
    for (const auto& expected : kBatch)
    {
        SCOPED_TRACE(std::string(expected.id));
        const auto object = LoadCommitted(expected.id);
        ASSERT_NE(object, nullptr);
        const auto& traits = *SpeciesOf(object).display;
        std::vector<HouseTheme> themes{ expected.theme };
        if (expected.alsoIn.has_value())
            themes.push_back(*expected.alsoIn);
        for (const auto theme : themes)
        {
            SCOPED_TRACE(std::string(HouseThemeName(theme)));
            buildHouse(HouseObjectOf(theme));
            if (HasFatalFailure())
                return;
            const auto* house = GetRide(ride);
            ASSERT_NE(house, nullptr);
            const auto kinds = HouseDisplayKinds(*house);
            ASSERT_GE(kinds.size(), 2u);
            for (const auto kind : kinds)
            {
                ASSERT_EQ(addTank(kind).error, GameActions::Status::ok);
                const auto tank = static_cast<uint8_t>(record()->tanks.size() - 1);
                const auto result = stock(tank, expected.id, traits.groupMin);
                if ((expected.kinds & DisplayKindBit(kind)) != 0)
                    EXPECT_EQ(result.error, GameActions::Status::ok) << DisplayKindName(kind);
                else
                {
                    EXPECT_NE(result.error, GameActions::Status::ok) << DisplayKindName(kind);
                    EXPECT_EQ(messageIdOf(result), STR_ZOO_WRONG_TANK_KIND) << DisplayKindName(kind);
                }
            }
        }
    }
}

TEST_F(ZooDisplayOnlyHouse, EveryZooParkHasTheHousesAndTheirSpeciesLoaded)
{
    ScriptedParkBuilder builder(gameState(), *context);
    ASSERT_TRUE(base(builder).finish().success);

    for (const auto& step : kHouseResearchOrder)
    {
        EXPECT_NE(loadedIndex(step.house), kObjectEntryIndexNull) << step.house;
        for (const auto id : step.species)
        {
            const auto index = loadedIndex(id);
            ASSERT_NE(index, kObjectEntryIndexNull) << id;
            EXPECT_TRUE(IsSpeciesResearched(gameState(), index)) << id << " should be researched: a park researches every species it does not list as uninvented (D-1704)";
        }
    }
}

TEST_F(ZooDisplayOnlyHouse, StartersResearchEachHouseBeforeItsSpecies)
{
    const auto uninventedAt = [this](const ResearchItem& item) -> std::optional<size_t> {
        const auto& list = gameState().researchItemsUninvented;
        const auto it = std::ranges::find(list, item);
        return it == list.end() ? std::nullopt : std::optional<size_t>(static_cast<size_t>(it - list.begin()));
    };
    const auto rideItem = [this](std::string_view object) {
        const auto entry = loadedIndex(object);
        const auto* rideEntry = GetRideEntryByIndex(entry);
        const auto type = rideEntry == nullptr ? kRideTypeNull : rideEntry->GetFirstNonNullRideType();
        return ResearchItem(Research::EntryType::ride, entry, type, ResearchCategory::shop, 0);
    };
    for (const auto& scenario : StarterScenarios())
    {
        SCOPED_TRACE(std::string(scenario.id));
        const auto built = BuildStarterScenario(gameState(), *context, scenario);
        ASSERT_TRUE(built.success) << built.error;
        const auto aquarium = uninventedAt(rideItem(kAquariumObjectId));
        ASSERT_TRUE(aquarium.has_value());
        for (const auto& step : kHouseResearchOrder)
        {
            const auto house = uninventedAt(rideItem(step.house));
            ASSERT_TRUE(house.has_value()) << step.house << " is not waiting to be researched";
            EXPECT_GT(*house, *aquarium) << "the existing aquarium research comes first";
            std::optional<size_t> last = house;
            for (const auto id : step.species)
            {
                const auto at = uninventedAt(AnimalResearchItem(loadedIndex(id)));
                ASSERT_TRUE(at.has_value()) << id << " is not waiting to be researched";
                EXPECT_GT(*at, *last) << id << " comes before its house or an earlier species";
                last = at;
            }
        }
    }
}

// M27: the Displays page lists four species a page. A terrarium takes eight species, so the window's second page has to
// buy what it shows: the line a click lands on is the species the stock action gets.
TEST_F(ZooDisplayOnlyHouse, BuyingFromThePageTwoLineBuysThatSpecies)
{
    constexpr size_t kLinesPerPage = 4;
    buildHouse("zoo.ride.house_reptile");
    if (HasFatalFailure())
        return;
    ASSERT_EQ(addTank(DisplayKind::terrarium).error, GameActions::Status::ok);
    const auto* house = GetRide(ride);
    ASSERT_NE(house, nullptr);

    // The species the window offers: every loaded one with a display block of a kind the house holds, in object order.
    std::vector<TankSpeciesEntry> offered;
    std::vector<ObjectEntryIndex> terrariumSpecies;
    auto& objects = context->GetObjectManager();
    for (size_t i = 0; i < getObjectEntryGroupCount(ObjectType::animal); i++)
    {
        const auto index = static_cast<ObjectEntryIndex>(i);
        const auto* object = objects.GetLoadedObject<AnimalObject>(index);
        if (object == nullptr || !object->getSpecies().display.has_value())
            continue;
        const auto& traits = *object->getSpecies().display;
        if ((traits.kinds & (kTerrarium | kHabitatCase)) == 0)
            continue;
        offered.push_back({ index, traits, IsSpeciesAvailable(gameState(), index), object->getSpecies().price });
        if ((traits.kinds & kTerrarium) != 0)
            terrariumSpecies.push_back(index);
    }
    ASSERT_GT(terrariumSpecies.size(), kLinesPerPage) << "more terrarium species than a page has lines, as the page limit hid";

    const auto kinds = HouseDisplayKinds(*house);
    const AquariumMoneyInput money{ .parkHasMoney = true, .cash = gameState().park.cash, .ticketPrice = 0 };
    const auto view = BuildAquariumView(record(), offered, money, kinds, kLinesPerPage, 1);
    const auto& row = view.rows[0];
    ASSERT_GT(row.pageCount, 1u);
    ASSERT_EQ(row.page, 1u);
    ASSERT_FALSE(row.lines.empty());

    // The first line of page two is the fifth species the terrarium takes; buying it buys that one and nothing else.
    EXPECT_EQ(row.lines[0].species, terrariumSpecies[kLinesPerPage]);
    ASSERT_TRUE(row.lines[0].canAdd);
    const auto bought = row.lines[0].species;
    ASSERT_EQ(run(AquariumStockAction(ride, 0, bought, 1)).error, GameActions::Status::ok);
    ASSERT_NE(record(), nullptr);
    const auto& stock = record()->tanks[0].stock;
    ASSERT_EQ(stock.size(), 1u) << "one species bought, nothing else";
    EXPECT_EQ(stock[0].species, bought);
    EXPECT_EQ(stock[0].count, 1u);
}

// D-3768: the Mouse House's habitat case opens on the species that live in a small-mammal house, not on whatever loaded
// first (the hellbender, iguana, tern and puffin pushed the chinchilla to page 5).
TEST_F(ZooDisplayOnlyHouse, TheMouseHouseHabitatCaseListsItsOwnSpeciesOnPageOne)
{
    constexpr size_t kLinesPerPage = 4;
    buildHouse("zoo.ride.house_small_mammal");
    if (HasFatalFailure())
        return;
    ASSERT_EQ(addTank(DisplayKind::habitatCase).error, GameActions::Status::ok);
    const auto* house = GetRide(ride);
    ASSERT_NE(house, nullptr);

    std::vector<TankSpeciesEntry> offered;
    ObjectEntryIndex chinchilla = kObjectEntryIndexNull;
    auto& objects = context->GetObjectManager();
    for (size_t i = 0; i < getObjectEntryGroupCount(ObjectType::animal); i++)
    {
        const auto index = static_cast<ObjectEntryIndex>(i);
        const auto* object = objects.GetLoadedObject<AnimalObject>(index);
        if (object == nullptr || !object->getSpecies().display.has_value())
            continue;
        const auto& traits = *object->getSpecies().display;
        if ((traits.kinds & (kHabitatCase | kNocturnalCase)) == 0)
            continue;
        offered.push_back({ index, traits, IsSpeciesAvailable(gameState(), index), object->getSpecies().price });
        if (object->GetIdentifier() == "zoo.animal.chinchilla")
            chinchilla = index;
    }
    ASSERT_NE(chinchilla, kObjectEntryIndexNull);

    const AquariumMoneyInput money{ .parkHasMoney = true, .cash = gameState().park.cash, .ticketPrice = 0 };
    const auto view = BuildAquariumView(
        record(), offered, money, HouseDisplayKinds(*house), kLinesPerPage, 0, HouseTheme::smallMammal);
    const auto& lines = view.rows[0].lines;
    ASSERT_EQ(lines.size(), kLinesPerPage);
    EXPECT_TRUE(std::any_of(lines.begin(), lines.end(), [&](const StockLineView& l) { return l.species == chinchilla; }))
        << "the chinchilla is on page one";
}
