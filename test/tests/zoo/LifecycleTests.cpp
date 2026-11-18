/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAnimalFixture.h"
#include "ZooTestData.h"

#include <algorithm>
#include <filesystem>
#include <openrct2/Context.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/Game.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/management/NewsItem.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/PlatformEnvironment.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooLifecycle : public ZooAnimalFixture
{
protected:
    GameActions::Result run(const GameActions::GameAction& action)
    {
        gInUpdateCode = true;
        auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        return result;
    }

    Animal* place(const TileCoordsXY& tile, uint8_t sex = AnimalPlaceAction::kAutoSex)
    {
        auto result = run(AnimalPlaceAction(tile.toCoordsXY(), capybara, sex));
        EXPECT_EQ(result.error, GameActions::Status::ok);
        if (result.error != GameActions::Status::ok)
            return nullptr;
        return gameState().entities.getEntity<Animal>(result.getData<AnimalPlaceActionResult>().animalId);
    }

    const LifecycleParams& params()
    {
        const auto* species = context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara);
        EXPECT_NE(species, nullptr);
        return *species->getSpecies().lifecycle;
    }

    std::vector<Animal*> animals()
    {
        std::vector<Animal*> list;
        for (auto* animal : EntityList<Animal>())
            list.push_back(animal);
        return list;
    }

    // News texts in the queue, oldest first.
    std::vector<std::string> news()
    {
        std::vector<std::string> texts;
        for (const auto& item : gameState().park.newsItems.queue)
        {
            if (!item.isEmpty())
                texts.push_back(item.text);
        }
        return texts;
    }

};

TEST_F(ZooLifecycle, PlacedAnimalIsYoungAdultMinoritySex)
{
    buildPark();
    const std::vector<TileCoordsXY> tiles = { { 5, 5 }, { 6, 5 }, { 5, 6 } };
    const std::vector<AnimalSex> sexes = { AnimalSex::female, AnimalSex::male, AnimalSex::female };
    for (size_t i = 0; i < tiles.size(); i++)
    {
        const auto* animal = place(tiles[i]);
        ASSERT_NE(animal, nullptr);
        EXPECT_EQ(animal->sex, sexes[i]) << i;
        EXPECT_EQ(animal->ageDays, params().maturityDays);
        EXPECT_EQ(animal->lifespanDays, PlacedLifespan(params(), animal->id.ToUnderlying()));
        EXPECT_EQ(animal->lifeStage(context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara)), LifeStage::adult);
        EXPECT_FALSE(animal->isPregnant());
    }
    // An explicit sex wins over the minority rule.
    const auto* male = place({ 6, 6 }, static_cast<uint8_t>(AnimalSex::male));
    ASSERT_NE(male, nullptr);
    EXPECT_EQ(male->sex, AnimalSex::male);
    // Anything else is refused.
    EXPECT_EQ(run(AnimalPlaceAction(TileCoordsXY{ 7, 7 }.toCoordsXY(), capybara, 2)).error, GameActions::Status::invalidParameters);
}

TEST_F(ZooLifecycle, AgesOneDayPerDayStart)
{
    buildPark();
    auto* animal = place({ 5, 5 });
    ASSERT_NE(animal, nullptr);
    const auto id = animal->id;
    const auto start = animal->ageDays;
    tickDays(5);
    animal = gameState().entities.getEntity<Animal>(id);
    ASSERT_NE(animal, nullptr);
    EXPECT_EQ(animal->ageDays, start + 5);
}

TEST_F(ZooLifecycle, DiesAtLifespanWithNews)
{
    buildPark();
    auto* old = place({ 5, 5 });
    auto* young = place({ 6, 6 });
    ASSERT_NE(old, nullptr);
    ASSERT_NE(young, nullptr);
    const auto oldId = old->id;
    const auto youngId = young->id;
    old->ageDays = static_cast<uint16_t>(old->lifespanDays - 2);
    const auto newsBefore = news().size();

    tickDays(1);
    ASSERT_NE(gameState().entities.getEntity<Animal>(oldId), nullptr) << "one day short of its lifespan";
    EXPECT_EQ(gameState().entities.getEntity<Animal>(oldId)->lifeStage(
                  context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara)),
              LifeStage::elder);
    tickDays(1);

    EXPECT_EQ(gameState().entities.getEntity<Animal>(oldId), nullptr);
    EXPECT_NE(gameState().entities.getEntity<Animal>(youngId), nullptr);
    EXPECT_EQ(GetZooState(gameState()).lifecycleTotals.deaths, 1u);
    const auto texts = news();
    ASSERT_EQ(texts.size(), newsBefore + 1);
    EXPECT_NE(texts.back().find("Capybara"), std::string::npos) << texts.back();
    EXPECT_NE(texts.back().find("old age"), std::string::npos) << texts.back();
}

TEST_F(ZooLifecycle, LastDeathDissolvesPen)
{
    buildPark();
    auto* animal = place({ 5, 5 });
    ASSERT_NE(animal, nullptr);
    animal->ageDays = static_cast<uint16_t>(animal->lifespanDays - 1);
    tick(1);
    ASSERT_EQ(GetZooState(gameState()).enclosures.all().size(), 1u);

    tickDays(1);
    tick(1);

    EXPECT_EQ(gameState().entities.getEntityListCount(EntityType::animal), 0u);
    EXPECT_TRUE(GetZooState(gameState()).enclosures.all().empty());
}

TEST_F(ZooLifecycle, ElderlyAnimalsSayTheyAreOld)
{
    buildPark();
    auto* animal = place({ 5, 5 });
    ASSERT_NE(animal, nullptr);
    const auto* species = context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara);
    auto thoughts = animal->thoughts(species);
    EXPECT_EQ(std::count(thoughts.begin(), thoughts.end(), AnimalThought::elderly), 0);
    animal->ageDays = ElderAge(params(), animal->lifespanDays);
    thoughts = animal->thoughts(species);
    EXPECT_EQ(std::count(thoughts.begin(), thoughts.end(), AnimalThought::elderly), 1);
}

// A species without `properties.lifecycle`: the module is given a capybara loaded without the block.
class ZooLifecycleWithoutBlock : public ZooAnimalFixture
{
protected:
    std::unique_ptr<Object> species;

    void SetUp() override
    {
        ZooAnimalFixture::SetUp();
        // Parsed (not loaded) while the first context is alive: object parsing needs one.
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(kCapybaraObjectId));
        root["properties"].erase("lifecycle");
        const auto dir = std::filesystem::temp_directory_path() / "zoo-lifecycle-without-block";
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        species = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        ASSERT_NE(species, nullptr);
        context.reset();
        const auto* object = static_cast<const AnimalObject*>(species.get());
        auto modules = std::make_unique<Sim::SimModuleRegistry>();
        modules->add(std::make_unique<ZooModule>([object](ObjectEntryIndex) { return object; }));
        context = CreateContext(
            CreatePlatformEnvironment(), Audio::CreateDummyAudioContext(), Ui::CreateDummyUiContext(), std::move(modules));
        ASSERT_TRUE(context->Initialise());
    }
};

TEST_F(ZooLifecycleWithoutBlock, SpeciesWithoutBlockNeverAges)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });
    auto* animal = spawnAnimal({ 5, 5 }, pen);
    ASSERT_NE(animal, nullptr);
    const auto id = animal->id;
    tickDays(3);
    animal = gameState().entities.getEntity<Animal>(id);
    ASSERT_NE(animal, nullptr);
    EXPECT_EQ(animal->ageDays, 0);
    EXPECT_EQ(animal->lifespanDays, 0);
    EXPECT_EQ(animal->lifeStage(static_cast<const AnimalObject*>(species.get())), LifeStage::adult);
}

// Spawned animals (scripted parks before M9, older saves) get a young-adult lifecycle on their first day.
TEST_F(ZooLifecycle, UnsetAnimalsBecomeYoungAdultsOnTheirFirstDay)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });
    auto* first = spawnAnimal({ 5, 5 }, pen);
    auto* second = spawnAnimal({ 6, 6 }, pen);
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    const auto firstId = first->id;
    const auto secondId = second->id;
    tickDays(1);
    first = gameState().entities.getEntity<Animal>(firstId);
    second = gameState().entities.getEntity<Animal>(secondId);
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(first->sex, AnimalSex::female);
    EXPECT_EQ(second->sex, AnimalSex::male);
    EXPECT_EQ(first->ageDays, params().maturityDays + 1);
    EXPECT_EQ(first->lifespanDays, PlacedLifespan(params(), firstId.ToUnderlying()));
}

// Growing up switches the image set at the day start without moving the animal or restarting its animation: per
// tick, the step never exceeds a walk step, the animation and frame carry on, and the drawn image is the same
// frame and view of the other set (D-1907).
TEST_F(ZooLifecycle, StageChangeKeepsPositionAndFrame)
{
    buildPark();
    auto* animal = place({ 5, 5 });
    ASSERT_NE(animal, nullptr);
    const auto id = animal->id;
    const auto* species = context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara);
    ASSERT_NE(species, nullptr);
    ASSERT_TRUE(species->hasJuvenileImages());
    animal->ageDays = static_cast<uint16_t>(params().maturityDays - 1);
    ASSERT_EQ(animal->lifeStage(species), LifeStage::juvenile);
    const int32_t walkSpeed = std::max<int32_t>(1, species->getSpecies().gaits.maxStepPerTick());

    struct Sample
    {
        CoordsXYZ position;
        AnimalAnimation anim;
        uint8_t frame;
        LifeStage stage;
        uint32_t image;
    };
    std::vector<Sample> trace;
    const auto sample = [&](const Animal& a) {
        return Sample{ a.getLocation(), a.anim, a.frame, a.lifeStage(species), a.getRelativeImage(*species, a.orientation) };
    };
    trace.push_back(sample(*animal));
    // The next day start is at most a day (528-546 ticks) away.
    constexpr uint32_t kMaxTicksPerDay = 1024;
    for (uint32_t t = 0; t < kMaxTicksPerDay && trace.back().stage == LifeStage::juvenile; t++)
    {
        tick(1);
        animal = gameState().entities.getEntity<Animal>(id);
        ASSERT_NE(animal, nullptr) << "vanished at tick " << t;
        trace.push_back(sample(*animal));
    }
    ASSERT_EQ(trace.back().stage, LifeStage::adult) << "never grew up";
    // A few more ticks as an adult.
    for (int t = 0; t < 16; t++)
    {
        tick(1);
        animal = gameState().entities.getEntity<Animal>(id);
        ASSERT_NE(animal, nullptr);
        trace.push_back(sample(*animal));
    }

    for (size_t i = 0; i < trace.size(); i++)
    {
        const auto& s = trace[i];
        SCOPED_TRACE("tick " + std::to_string(i));
        EXPECT_NE(s.position.x, kLocationNull) << "invisible";
        if (i == 0)
            continue;
        const auto& before = trace[i - 1];
        const auto step = std::abs(s.position.x - before.position.x) + std::abs(s.position.y - before.position.y);
        EXPECT_LE(step, walkSpeed);
        if (s.stage != before.stage)
        {
            // The switch itself: same animation, the frame carries on, and only the set changes.
            EXPECT_EQ(s.anim, before.anim);
            const auto frames = species->getFrameCount(s.anim);
            EXPECT_TRUE(s.frame == before.frame || s.frame == (before.frame + 1) % frames)
                << int(before.frame) << " -> " << int(s.frame);
            EXPECT_NE(s.image, before.image);
        }
    }
    // Each sample draws its stage's set: the image is that set's for the animation, frame and view it shows.
    for (const auto& s : trace)
    {
        bool matches = false;
        for (uint8_t view = 0; view < AnimalObject::kNumViews; view++)
            matches = matches || s.image == species->getRelativeImage(s.anim, s.frame, view, s.stage);
        EXPECT_TRUE(matches) << "stage " << LifeStageName(s.stage);
    }
}
