/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/care/AnimalCare.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/welfare/Welfare.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// M11 step 5: illness and injury in the running sim (D-2101, D-2103).
class ZooAnimalCare : public ZooTestFixture
{
protected:
    // An ill animal at this health reaches 0 within three days (3 a needs update, about 4 updates a day).
    static constexpr uint8_t kFrailHealth = 30;
    static constexpr uint32_t kDaysToDie = 5;

    void build()
    {
        const auto* scenario = FindScriptedScenario("m1-capybara");
        ASSERT_NE(scenario, nullptr);
        seed();
        const auto built = scenario->build(gameState(), *context, scenario->defaults);
        ASSERT_TRUE(built.success) << built.error;
        tick(1);
    }

    ZooState& zoo()
    {
        return GetZooState(gameState());
    }

    static std::vector<Animal*> Animals()
    {
        std::vector<Animal*> list;
        for (auto* animal : EntityList<Animal>())
            list.push_back(animal);
        return list;
    }

    std::vector<std::string> news()
    {
        std::vector<std::string> texts;
        for (const auto& item : gameState().park.newsItems.queue)
            if (!item.isEmpty())
                texts.push_back(item.text);
        return texts;
    }

    static bool Has(const std::vector<AnimalThought>& thoughts, AnimalThought thought)
    {
        return std::find(thoughts.begin(), thoughts.end(), thought) != thoughts.end();
    }

    static const AnimalObject* SpeciesOf(const Animal& animal)
    {
        return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
    }
};

TEST_F(ZooAnimalCare, IllAnimalDiesWithNewsWithoutVet)
{
    ASSERT_NO_FATAL_FAILURE(build());
    auto* patient = Animals().front();
    const auto id = patient->id;
    patient->condition = AnimalCondition::ill;
    patient->health = kFrailHealth;
    patient->pregnancyDays = 3; // the young are lost with her (D-1906)
    patient->litter = 2;
    EXPECT_TRUE(Has(patient->thoughts(SpeciesOf(*patient)), AnimalThought::ill));
    const auto before = Animals().size();

    // Day by day, so the news is read the day it is queued (an old item moves to the archive).
    for (uint32_t day = 0; day < kDaysToDie && gameState().entities.getEntity<Animal>(id) != nullptr; day++)
        tickDays(1);

    EXPECT_EQ(gameState().entities.getEntity<Animal>(id), nullptr) << "the ill animal died";
    EXPECT_EQ(Animals().size(), before - 1);
    EXPECT_EQ(zoo().careTotals.illnessDeaths, 1u);
    EXPECT_EQ(zoo().lifecycleTotals.deaths, 1u);
    EXPECT_EQ(zoo().lifecycleTotals.births, 0u);
    const auto texts = news();
    EXPECT_TRUE(std::any_of(texts.begin(), texts.end(), [](const std::string& text) {
        return text.find("died of illness") != std::string::npos;
    })) << "a news item names the cause";
}

TEST_F(ZooAnimalCare, InjuredAnimalSurvives)
{
    ASSERT_NO_FATAL_FAILURE(build());
    auto* patient = Animals().front();
    const auto id = patient->id;
    patient->condition = AnimalCondition::injured;
    const auto cap = SpeciesOf(*patient)->getSpecies().care->injuryHealthCap;

    tickDays(20);

    patient = gameState().entities.getEntity<Animal>(id);
    ASSERT_NE(patient, nullptr) << "an injury never kills";
    EXPECT_EQ(patient->condition, AnimalCondition::injured);
    EXPECT_GT(patient->conditionDays, 15u);
    EXPECT_LE(patient->health, cap);
    EXPECT_GT(patient->health, 0u);
    EXPECT_TRUE(Has(patient->thoughts(SpeciesOf(*patient)), AnimalThought::injured));
    EXPECT_EQ(zoo().careTotals.illnessDeaths, 0u);
}

TEST_F(ZooAnimalCare, SpeciesWithoutBlockNeverIll)
{
    ASSERT_NO_FATAL_FAILURE(build());
    auto root = Json::ReadFromFile(CommittedObjectJsonPath(kCapybaraObjectId));
    root["properties"].erase("care");
    const auto dir = std::filesystem::temp_directory_path() / "zoo-care-no-block";
    std::filesystem::create_directories(dir);
    const auto path = (dir / "object.json").string();
    Json::WriteToFile(path, root);
    const auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
    std::filesystem::remove_all(dir);
    ASSERT_NE(object, nullptr);
    const auto* careless = static_cast<const AnimalObject*>(object.get());
    ASSERT_FALSE(careless->getSpecies().care.has_value());
    const SpeciesLookup lookup = [careless](ObjectEntryIndex) { return careless; };

    const auto random = ScenarioRandState();
    constexpr uint8_t kBoost = 255;
    for (uint32_t day = 0; day < 365; day++)
        RunCareDay(gameState(), lookup, kBoost);

    for (const auto* animal : Animals())
        EXPECT_EQ(animal->condition, AnimalCondition::none);
    EXPECT_EQ(zoo().careTotals.illnesses + zoo().careTotals.injuries, 0u);
    EXPECT_EQ(ScenarioRandState().s0, random.s0) << "no care block, no draws";
    EXPECT_EQ(ScenarioRandState().s1, random.s1);
}

TEST_F(ZooAnimalCare, DeterministicAcrossSaveReloadWhileIll)
{
    ASSERT_NO_FATAL_FAILURE(build());
    auto animals = Animals();
    animals[0]->condition = AnimalCondition::ill;
    animals[0]->health = 120;
    animals[1]->condition = AnimalCondition::injured;
    tickDays(1);

    MemoryStream saved;
    ParkFileExporter().Export(gameState(), saved, kParkFileNetCompressionLevel);
    saved.SetPosition(0);

    struct Sample
    {
        std::array<std::byte, 20> checksum{};
        size_t animals{};
        uint32_t illnessDeaths{};
        uint32_t random{};
        bool operator==(const Sample&) const = default;
    };
    const auto sample = [this]() {
        Sample s;
        const auto raw = gameState().entities.getAllEntitiesChecksum().raw;
        std::copy_n(raw.begin(), s.checksum.size(), s.checksum.begin());
        s.animals = Animals().size();
        s.illnessDeaths = zoo().careTotals.illnessDeaths;
        s.random = ScenarioRandState().s0;
        return s;
    };
    // Ten days on from the save, tick by tick: the ill one dies within them.
    constexpr uint32_t kTicks = 10 * 560;
    std::vector<Sample> straight;
    for (uint32_t t = 0; t < kTicks; t++)
    {
        gameStateUpdateLogic();
        straight.push_back(sample());
    }
    ASSERT_EQ(straight.back().illnessDeaths, 1u) << "the illness runs its course within the run";
    ASSERT_TRUE(context->LoadParkFromStream(&saved, ""));
    for (uint32_t t = 0; t < kTicks; t++)
    {
        gameStateUpdateLogic();
        ASSERT_EQ(sample(), straight[t]) << "tick " << t;
    }
}
