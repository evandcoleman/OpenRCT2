/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAnimalFixture.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/actions/EnclosureSetBreedingAction.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

/**
 * A 20x20 park with one fenced 6x6 pen (tiles 4..9: 36 tiles, room for 9 capybaras at 4 tiles each) and a path
 * along its north fence. Every need is topped up each tick unless a test says otherwise, so welfare stays full.
 */
class ZooBreeding : public ZooAnimalFixture
{
protected:
    static constexpr TileCoordsXY kPenMin{ 4, 4 };
    static constexpr TileCoordsXY kPenMax{ 9, 9 };
    static constexpr uint32_t kPenCapacity = 9;

    bool keepContent = true;

    void buildBreedingPark()
    {
        auto result = ScriptedParkBuilder(gameState(), *context)
                          .map(20, 20)
                          .flatLand(14)
                          .ownAll()
                          .fenceRect(kPenMin, kPenMax)
                          .pathLine({ 3, 3 }, { 10, 3 })
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
    }

    GameActions::Result run(const GameActions::GameAction& action)
    {
        gInUpdateCode = true;
        auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        return result;
    }

    Animal* place(const TileCoordsXY& tile, AnimalSex sex)
    {
        auto result = run(AnimalPlaceAction(tile.toCoordsXY(), capybara, static_cast<uint8_t>(sex)));
        EXPECT_EQ(result.error, GameActions::Status::ok);
        if (result.error != GameActions::Status::ok)
            return nullptr;
        return gameState().entities.getEntity<Animal>(result.getData<AnimalPlaceActionResult>().animalId);
    }

    const LifecycleParams& params()
    {
        return *context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara)->getSpecies().lifecycle;
    }

    std::vector<Animal*> animals()
    {
        std::vector<Animal*> list;
        for (auto* animal : EntityList<Animal>())
            list.push_back(animal);
        return list;
    }

    size_t animalCount()
    {
        return gameState().entities.getEntityListCount(EntityType::animal);
    }

    size_t pregnantCount()
    {
        size_t count = 0;
        for (const auto* animal : animals())
            count += animal->isPregnant() ? 1 : 0;
        return count;
    }

    EnclosureId pen()
    {
        const auto& all = GetZooState(gameState()).enclosures.all();
        return all.empty() ? EnclosureId::GetNull() : all.front().id;
    }

    void setNeeds(uint8_t value)
    {
        for (auto* animal : animals())
        {
            animal->fullness = value;
            animal->thirst = value;
            animal->space = value;
            animal->enrichment = value;
            animal->health = value;
            animal->habitat = value;
            animal->social = value;
            animal->welfare = value;
        }
    }

    // One tick with needs held (full when keepContent, else empty) and no dung, so welfare is what the test says.
    void step()
    {
        setNeeds(keepContent ? Animal::kMaxNeed : 0);
        gameStateUpdateLogic();
        clearDung();
    }

    // Steps until `days` day boundaries have passed (as tickDays).
    void stepDays(uint32_t days)
    {
        for (uint32_t i = 0; i < days; i++)
        {
            const auto day = gameState().date.GetDay();
            const auto month = gameState().date.GetMonthsElapsed();
            while (gameState().date.GetDay() == day && gameState().date.GetMonthsElapsed() == month)
                step();
        }
    }

    // A pregnant female due at the next day's pass.
    Animal* dueMother(const TileCoordsXY& tile, uint8_t litter)
    {
        auto* mother = place(tile, AnimalSex::female);
        if (mother == nullptr)
            return nullptr;
        mother->litter = litter;
        mother->pregnancyDays = static_cast<uint16_t>(params().gestationDays - 1);
        return mother;
    }

    // Recreates the context with a zoo module holding `limits`.
    void useLimits(const PopulationLimits& limits)
    {
        context.reset();
        auto modules = std::make_unique<Sim::SimModuleRegistry>();
        modules->add(std::make_unique<ZooModule>(limits));
        context = CreateContext(
            CreatePlatformEnvironment(), Audio::CreateDummyAudioContext(), Ui::CreateDummyUiContext(), std::move(modules));
        ASSERT_TRUE(context->Initialise());
    }
};

TEST_F(ZooBreeding, ConceivesOnlyWithAdultMaleAndWelfare)
{
    // A content adult pair conceives within a month.
    buildBreedingPark();
    place({ 5, 5 }, AnimalSex::male);
    place({ 7, 7 }, AnimalSex::female);
    stepDays(30);
    EXPECT_EQ(pregnantCount(), 1u);
    EXPECT_EQ(GetZooState(gameState()).lifecycleTotals.births, 0u);

    // The same pair, miserable: no conception.
    buildBreedingPark();
    place({ 5, 5 }, AnimalSex::male);
    place({ 7, 7 }, AnimalSex::female);
    keepContent = false;
    stepDays(30);
    EXPECT_EQ(pregnantCount(), 0u);

    // A content female with only a juvenile male: no conception.
    keepContent = true;
    buildBreedingPark();
    auto* male = place({ 5, 5 }, AnimalSex::male);
    ASSERT_NE(male, nullptr);
    male->ageDays = 0;
    place({ 7, 7 }, AnimalSex::female);
    stepDays(30);
    EXPECT_EQ(pregnantCount(), 0u);
}

TEST_F(ZooBreeding, BirthAtMotherPositionInsidePen)
{
    buildBreedingPark();
    place({ 5, 5 }, AnimalSex::male);
    auto* mother = dueMother({ 7, 7 }, 2);
    ASSERT_NE(mother, nullptr);
    const auto motherId = mother->id;
    const auto home = pen();
    ASSERT_FALSE(home.IsNull());

    std::vector<EntityId> young;
    for (uint32_t t = 0; t < 1200 && young.empty(); t++)
    {
        step();
        for (auto* animal : animals())
        {
            if (animal->ageDays == 0 && animal->lifespanDays > 0)
                young.push_back(animal->id);
        }
    }
    ASSERT_EQ(young.size(), 2u);
    mother = gameState().entities.getEntity<Animal>(motherId);
    ASSERT_NE(mother, nullptr);
    EXPECT_FALSE(mother->isPregnant());
    EXPECT_EQ(mother->breedCooldownDays, params().breedingIntervalDays);
    const auto* species = context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara);
    for (const auto id : young)
    {
        const auto* baby = gameState().entities.getEntity<Animal>(id);
        ASSERT_NE(baby, nullptr);
        // First traced tick: exactly where the mother stands, in her pen, a juvenile, standing still.
        EXPECT_EQ(baby->getLocation(), mother->getLocation());
        EXPECT_EQ(baby->enclosure, home);
        EXPECT_EQ(baby->lifeStage(species), LifeStage::juvenile);
        EXPECT_EQ(baby->state, AnimalState::idle);
        EXPECT_GE(baby->lifespanDays, params().lifespanDays - params().lifespanDays / 10);
        EXPECT_LE(baby->lifespanDays, params().lifespanDays + params().lifespanDays / 10);
    }
    EXPECT_EQ(GetZooState(gameState()).lifecycleTotals.births, 2u);

    // Traced afterwards: never outside the pen, never more than walkSpeed per tick (no teleport).
    std::vector<CoordsXYZ> last;
    for (const auto id : young)
        last.push_back(gameState().entities.getEntity<Animal>(id)->getLocation());
    for (uint32_t t = 0; t < 2000; t++)
    {
        step();
        const auto* enclosure = GetZooState(gameState()).enclosures.get(home);
        ASSERT_NE(enclosure, nullptr);
        for (size_t i = 0; i < young.size(); i++)
        {
            const auto* baby = gameState().entities.getEntity<Animal>(young[i]);
            ASSERT_NE(baby, nullptr);
            const auto here = baby->getLocation();
            EXPECT_TRUE(TileInEnclosure(*enclosure, TileCoordsXY{ CoordsXY{ here.x, here.y } })) << "tick " << t;
            EXPECT_LE(std::abs(here.x - last[i].x) + std::abs(here.y - last[i].y), species->getSpecies().gaits.maxStepPerTick())
                << "tick " << t;
            last[i] = here;
        }
    }
}

TEST_F(ZooBreeding, NeverExceedsPenCapacity)
{
    buildBreedingPark();
    // Four animals with three litters of three due (the player filled the pen after they conceived): only five
    // young fit.
    place({ 5, 5 }, AnimalSex::male);
    dueMother({ 6, 6 }, 3);
    dueMother({ 7, 7 }, 3);
    dueMother({ 8, 8 }, 3);
    ASSERT_EQ(animalCount(), 4u);
    for (uint32_t day = 0; day < 20; day++)
    {
        stepDays(1);
        EXPECT_LE(animalCount(), kPenCapacity) << "day " << day;
    }
    EXPECT_EQ(animalCount(), kPenCapacity);
    EXPECT_EQ(GetZooState(gameState()).lifecycleTotals.births, kPenCapacity - 4);
    EXPECT_EQ(pregnantCount(), 0u) << "a full pen holds no new pregnancy";
}

TEST_F(ZooBreeding, StopsAtInjectedParkCapAndEntityReserve)
{
    // The park cap: three animals at most, so one of a litter of three is born.
    useLimits(PopulationLimits{ 3, kMinFreeEntitiesForAnimal });
    buildBreedingPark();
    place({ 5, 5 }, AnimalSex::male);
    dueMother({ 7, 7 }, 3);
    stepDays(1);
    EXPECT_EQ(animalCount(), 3u);

    // The entity reserve: one free slot above it, so one is born. Measured a day after placing, once the
    // purchase's money effects have gone; the run is repeated with the reserve set from it.
    const auto setUp = [this]() {
        buildBreedingPark();
        place({ 5, 5 }, AnimalSex::male);
        auto* mother = place({ 7, 7 }, AnimalSex::female);
        stepDays(1);
        mother->litter = 3;
        mother->pregnancyDays = static_cast<uint16_t>(params().gestationDays - 1);
    };
    setUp();
    const auto free = gameState().entities.getNumFreeEntities();
    useLimits(PopulationLimits{ kMaxAnimalsInPark, static_cast<uint16_t>(free - 1) });
    setUp();
    ASSERT_EQ(gameState().entities.getNumFreeEntities(), free);
    ASSERT_EQ(animalCount(), 2u);
    stepDays(1);
    EXPECT_EQ(animalCount(), 3u);
    EXPECT_GE(gameState().entities.getNumFreeEntities(), free - 1);
}

TEST_F(ZooBreeding, BreedingOffStopsConception)
{
    buildBreedingPark();
    place({ 5, 5 }, AnimalSex::male);
    place({ 7, 7 }, AnimalSex::female);
    tick(1);
    ASSERT_FALSE(pen().IsNull());
    ASSERT_EQ(run(EnclosureSetBreedingAction(pen(), false)).error, GameActions::Status::ok);
    EXPECT_FALSE(GetZooState(gameState()).enclosures.get(pen())->breedingAllowed);
    stepDays(30);
    EXPECT_EQ(pregnantCount(), 0u);

    // Back on: the pair conceives again.
    ASSERT_EQ(run(EnclosureSetBreedingAction(pen(), true)).error, GameActions::Status::ok);
    stepDays(30);
    EXPECT_EQ(pregnantCount(), 1u);

    // An unknown pen is refused.
    EXPECT_EQ(
        run(EnclosureSetBreedingAction(EnclosureId::FromUnderlying(999), false)).error,
        GameActions::Status::invalidParameters);
}

TEST_F(ZooBreeding, UnhousedNeverBreed)
{
    buildBreedingPark();
    // Outside every fence: never housed.
    auto* male = spawnAnimal({ 15, 15 }, EnclosureId::GetNull());
    auto* female = spawnAnimal({ 15, 16 }, EnclosureId::GetNull());
    ASSERT_NE(male, nullptr);
    ASSERT_NE(female, nullptr);
    female->sex = AnimalSex::female;
    female->ageDays = params().maturityDays;
    female->lifespanDays = params().lifespanDays;
    male->sex = AnimalSex::male;
    male->ageDays = params().maturityDays;
    male->lifespanDays = params().lifespanDays;
    // Without the daily care pass, so the escape deadline (M11, D-2112) leaves the pair loose for the month.
    auto* module = dynamic_cast<ZooModule*>(context->GetSimModules().find(ZooModule::kId));
    ASSERT_NE(module, nullptr);
    module->setCareSettings({ .enabled = false });
    stepDays(30);
    EXPECT_EQ(pregnantCount(), 0u);
    EXPECT_EQ(animalCount(), 2u);
}

TEST_F(ZooBreeding, DeterministicAcrossSaveReloadMidPregnancy)
{
    buildBreedingPark();
    place({ 5, 5 }, AnimalSex::male);
    auto* mother = place({ 7, 7 }, AnimalSex::female);
    ASSERT_NE(mother, nullptr);
    mother->litter = 2;
    mother->pregnancyDays = static_cast<uint16_t>(params().gestationDays - 3);
    tickDays(1);

    MemoryStream saved;
    ParkFileExporter().Export(gameState(), saved, kParkFileNetCompressionLevel);
    saved.SetPosition(0);

    struct Sample
    {
        std::array<std::byte, 20> checksum{};
        size_t animals{};
        uint32_t births{};
        uint32_t random{};
        bool operator==(const Sample&) const = default;
    };
    const auto sample = [this]() {
        Sample s;
        const auto raw = gameState().entities.getAllEntitiesChecksum().raw;
        std::copy_n(raw.begin(), s.checksum.size(), s.checksum.begin());
        s.animals = animalCount();
        s.births = GetZooState(gameState()).lifecycleTotals.births;
        s.random = ScenarioRandState().s0;
        return s;
    };
    // The unbroken run: four days on from the save, tick by tick.
    constexpr uint32_t kTicks = 4 * 560;
    std::vector<Sample> straight;
    for (uint32_t t = 0; t < kTicks; t++)
    {
        gameStateUpdateLogic();
        straight.push_back(sample());
    }
    ASSERT_GT(straight.back().births, 0u) << "the litter is born within the run";
    // The same four days after reloading the save.
    ASSERT_TRUE(context->LoadParkFromStream(&saved, ""));
    for (uint32_t t = 0; t < kTicks; t++)
    {
        gameStateUpdateLogic();
        ASSERT_EQ(sample(), straight[t]) << "tick " << t;
    }
}
