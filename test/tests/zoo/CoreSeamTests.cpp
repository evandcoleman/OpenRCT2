/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The M3 core seams (PLAN 1.6): registries through which a sim module adds entity types,
// staff types, game actions and object types without the core naming them.

#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameAction.hpp>
#include <openrct2/actions/GameActionRegistry.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/Duck.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityTypeRegistry.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/entity/StaffTypeRegistry.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectTypes.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/peep/PeepAnimations.h>
#include <openrct2/scripting/ScriptEngine.h>
#include <openrct2/zoo/care/Care.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/staff/ZookeeperBehaviour.h>
#include <stdexcept>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

TEST(ZooSeamEntityTypes, RegistryKeepsOneDescriptorPerTypeInIdOrder)
{
    EntityTypeRegistry registry;
    constexpr EntityTypeDescriptor kLater{ .type = EntityType::animal };
    constexpr EntityTypeDescriptor kEarlier{ .type = EntityType::duck };
    constexpr EntityTypeDescriptor kClash{ .type = EntityType::duck };

    registry.add(kLater);
    registry.add(kEarlier);
    registry.add(kEarlier); // a second Context registering the same module is fine

    ASSERT_EQ(registry.all().size(), 2u);
    EXPECT_EQ(registry.all()[0], &kEarlier);
    EXPECT_EQ(registry.all()[1], &kLater);
    EXPECT_EQ(registry.find(EntityType::duck), &kEarlier);
    EXPECT_EQ(registry.find(EntityType::guest), nullptr);
    EXPECT_THROW(registry.add(kClash), std::logic_error);
}

TEST(ZooSeamEntityTypes, DuckIsACoreDescriptorType)
{
    const auto* duck = FindEntityTypeDescriptor(EntityType::duck);
    ASSERT_NE(duck, nullptr);
    EXPECT_TRUE(duck->isMisc);
    EXPECT_FALSE(duck->isChecksummed);
    EXPECT_EQ(duck->scriptName, "duck");
    EXPECT_EQ(FindEntityTypeDescriptor(EntityType::guest), nullptr) << "upstream types keep their switch cases";
}

class ZooSeamDuck : public ZooTestFixture
{
protected:
    void buildPark()
    {
        seed();
        auto result = Zoo::ScriptedParkBuilder(gameState(), *context).map(32, 32).flatLand(14).ownAll().finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    std::vector<Duck> ducks()
    {
        std::vector<Duck> result;
        for (auto* duck : EntityList<Duck>())
            result.push_back(*duck);
        return result;
    }
};

TEST_F(ZooSeamDuck, DucksUpdateAsMiscAndSurviveSaveAndLoad)
{
    buildPark();
    Duck::create({ 16 * 32, 16 * 32 });
    ASSERT_EQ(ducks().size(), 1u);
    EXPECT_EQ(gameState().entities.getMiscEntityCount(), 1u);

    const auto before = ducks().front();
    tick(3);
    const auto after = ducks().front();
    EXPECT_NE(after.frame, before.frame) << "updateAllMiscEntities reaches the duck through its descriptor";

    MemoryStream ms;
    ParkFileExporter().Export(gameState(), ms, 0);
    ms.SetPosition(0);
    ASSERT_TRUE(context->LoadParkFromStream(&ms, ""));
    const auto loaded = ducks();
    ASSERT_EQ(loaded.size(), 1u);
    EXPECT_EQ(loaded.front().id, after.id);
    EXPECT_EQ(loaded.front().frame, after.frame);
    EXPECT_EQ(loaded.front().targetX, after.targetX);
    EXPECT_EQ(loaded.front().targetY, after.targetY);
    EXPECT_EQ(loaded.front().state, after.state);
}

TEST_F(ZooSeamDuck, FlyingDucksAreFloatingEntities)
{
    buildPark();
    Duck::create({ 16 * 32, 16 * 32 });
    ASSERT_TRUE(EntityList<Duck>().begin() != EntityList<Duck>().end());
    ASSERT_TRUE((*EntityList<Duck>().begin())->isFlying());

    EXPECT_EQ(gameState().entities.removeFloatingEntities(), 1u);
    EXPECT_TRUE(ducks().empty());
}

class ZooSeamModule : public ZooTestFixture
{
};

TEST_F(ZooSeamModule, ZooModuleRegistersTheAnimalEntityType)
{
    const auto* animal = FindEntityTypeDescriptor(EntityType::animal);
    ASSERT_NE(animal, nullptr);
    EXPECT_EQ(animal->scriptName, "animal");
    EXPECT_FALSE(animal->isMisc) << "ZooModule updates animals, not updateAllMiscEntities";
    EXPECT_TRUE(animal->isTweened);
    EXPECT_TRUE(animal->isChecksummed);
    EXPECT_EQ(animal->parkFileMinVersion, kAnimalEntitiesVersion);
}

TEST(ZooSeamStaffTypes, UpstreamRowsKeepTheirBehaviourValues)
{
    EXPECT_EQ(GetStaffWage(StaffType::handyman), 50.00_GBP);
    EXPECT_EQ(GetStaffWage(StaffType::mechanic), 80.00_GBP);
    EXPECT_EQ(GetStaffWage(StaffType::security), 60.00_GBP);
    EXPECT_EQ(GetStaffWage(StaffType::entertainer), 55.00_GBP);
    EXPECT_EQ(GetStaffWage(StaffType::count), 50.00_GBP) << "an unknown type is paid as a handyman";
    EXPECT_EQ(getAnimationPeepType(StaffType::mechanic), AnimationPeepType::mechanic);
    EXPECT_EQ(getAnimationPeepType(StaffType::count), AnimationPeepType::entertainer);
    EXPECT_EQ(StaffGetColour(StaffType::entertainer), Drawing::Colour::black);
    EXPECT_EQ(GetStaffTypeRegistry().findByScriptName("security")->type, StaffType::security);
}

TEST(ZooSeamStaffTypes, RegistryRejectsASecondRowForATakenSlot)
{
    StaffTypeRegistry registry;
    constexpr StaffTypeDescriptor kRow{ .type = StaffType::zookeeper, .scriptName = "a" };
    constexpr StaffTypeDescriptor kOther{ .type = StaffType::zookeeper, .scriptName = "b" };
    registry.add(kRow);
    registry.add(kRow);
    EXPECT_THROW(registry.add(kOther), std::logic_error);
    EXPECT_EQ(registry.findByScriptName("a"), &kRow);
    EXPECT_EQ(registry.find(StaffType::handyman), nullptr);
}

// M11 (D-2115): the staff list's module tabs are the registry's rows past the four core types, in StaffType order
// whatever order the module added them in.
TEST(ZooStaffList, ModuleTabsFromRegistry)
{
    constexpr StaffTypeDescriptor kHandyman{ .type = StaffType::handyman, .scriptName = "handyman" };
    constexpr StaffTypeDescriptor kVet{ .type = StaffType::vet, .scriptName = "vet", .pluralStringId = 2 };
    constexpr StaffTypeDescriptor kKeeper{ .type = StaffType::zookeeper, .scriptName = "zookeeper", .pluralStringId = 1 };
    StaffTypeRegistry registry;
    registry.add(kHandyman);
    EXPECT_TRUE(ModuleStaffTabRows(registry).empty()) << "core rows keep their fixed tabs";

    registry.add(kVet);
    registry.add(kKeeper);
    const auto tabs = ModuleStaffTabRows(registry);
    ASSERT_EQ(tabs.size(), 2u);
    EXPECT_EQ(tabs[0], &kKeeper);
    EXPECT_EQ(tabs[1], &kVet);
}

TEST_F(ZooSeamModule, ZooModuleAddsTheZookeeperRow)
{
    const auto* keeper = FindStaffTypeDescriptor(StaffType::zookeeper);
    ASSERT_NE(keeper, nullptr);
    EXPECT_EQ(keeper->scriptName, "zookeeper");
    EXPECT_EQ(GetStaffWage(StaffType::zookeeper), Zoo::kZookeeperWage);
    EXPECT_EQ(StaffGetColour(StaffType::zookeeper), Zoo::kZookeeperColour);
    EXPECT_EQ(getAnimationPeepType(StaffType::zookeeper), AnimationPeepType::zookeeper);
    EXPECT_TRUE(getAnimationsByPeepType(AnimationPeepType::zookeeper).find("staffWatering")
                != getAnimationsByPeepType(AnimationPeepType::zookeeper).end());
    EXPECT_EQ(GetStaffTypeRegistry().findByAnimationObjectName("zookeeper"), keeper);
}

TEST(ZooSeamActions, ModuleActionsCannotTakeACoreSlot)
{
    GameActions::ModuleActionRegistry registry;
    const auto factory = []() -> GameActions::GameAction* { return nullptr; };
    EXPECT_THROW(registry.add(GameCommand::placePath, factory, "x", "x"), std::logic_error);
    EXPECT_THROW(registry.add(GameCommand::count, factory, "x", "x"), std::logic_error);
    registry.add(GameCommand::placeAnimal, factory, "Mine", "mine");
    registry.add(GameCommand::placeAnimal, factory, "Mine", "mine");
    EXPECT_EQ(registry.findByScriptName("mine"), GameCommand::placeAnimal);
    EXPECT_EQ(registry.findByScriptName("footpathplace"), std::nullopt);
}

TEST_F(ZooSeamModule, ZooModuleRegistersItsActions)
{
    EXPECT_TRUE(GameActions::IsValidId(EnumValue(GameCommand::placeAnimal)));
    EXPECT_TRUE(GameActions::IsValidId(EnumValue(GameCommand::removeAnimal)));
    EXPECT_STREQ(GameActions::GetName(GameCommand::placeAnimal), "Zoo::AnimalPlaceAction");
    auto action = GameActions::Create(GameCommand::removeAnimal);
    ASSERT_NE(action, nullptr);
    EXPECT_EQ(action->GetType(), GameCommand::removeAnimal);
    EXPECT_EQ(GameActions::GetModuleActionRegistry().findByScriptName("animalplace"), GameCommand::placeAnimal);
}

TEST_F(ZooSeamModule, ZooModuleRegistersTheAnimalObjectType)
{
    const auto& registry = ObjectFactory::GetModuleObjectTypeRegistry();
    ASSERT_NE(registry.find(ObjectType::animal), nullptr);
    EXPECT_EQ(registry.findByJsonName("animal"), ObjectType::animal);
    EXPECT_EQ(registry.findByJsonName("ride"), std::nullopt) << "core object types stay in the core map";
    auto object = ObjectFactory::CreateObject(ObjectType::animal);
    ASSERT_NE(object, nullptr);
    EXPECT_NE(dynamic_cast<Zoo::AnimalObject*>(object.get()), nullptr);
}

#ifdef ENABLE_SCRIPTING
TEST_F(ZooSeamModule, PluginsSeeAnimalsThroughScAnimal)
{
    seed();
    auto builder = Zoo::ScriptedParkBuilder(gameState(), *context);
    builder.map(32, 32).flatLand(14).ownAll().pathLine({ 8, 12 }, { 16, 12 }).fenceRect({ 9, 13 }, { 15, 19 });
    builder.animal({ 11, 16 }).animal({ 12, 16 });
    auto result = builder.finish();
    ASSERT_TRUE(result.success) << result.error;
    tick(1);

    auto& engine = static_cast<Scripting::ScriptEngine&>(context->GetScriptEngine());
    if (engine.GetContext() == nullptr)
        engine.Initialise();
    JSContext* ctx = engine.GetContext();
    const std::string code = R"js(
        (function () {
            var all = map.getAllEntities("animal");
            var first = map.getEntity(all[0].id);
            var onTile = map.getAllEntitiesOnTile("animal", { x: first.x, y: first.y });
            return JSON.stringify({
                count: all.length,
                type: first.type,
                species: first.species,
                enclosure: first.enclosure,
                housed: first.housed,
                state: typeof first.state,
                welfare: typeof first.welfare,
                fed: first.needs.food > 200,
                onTile: onTile.length > 0 && onTile[0].species === first.species
            });
        })()
    )js";
    JSValue value = JS_Eval(ctx, code.c_str(), code.size(), "<zoo-seam-test>", JS_EVAL_TYPE_GLOBAL);
    ASSERT_FALSE(JS_IsException(value));
    const char* text = JS_ToCString(ctx, value);
    ASSERT_NE(text, nullptr);
    const std::string json = text;
    JS_FreeCString(ctx, text);
    JS_FreeValue(ctx, value);

    EXPECT_EQ(
        json,
        R"({"count":2,"type":"animal","species":"zoo.animal.capybara","enclosure":0,"housed":true,"state":"string",)"
        R"("welfare":"number","fed":true,"onTile":true})");
}
// M9: plugins read an animal's sex, age, stage and pregnancy (read-only, like the rest of ScAnimal).
using ZooScripting = ZooSeamModule;
TEST_F(ZooScripting, AnimalLifecycleProperties)
{
    seed();
    auto builder = Zoo::ScriptedParkBuilder(gameState(), *context);
    builder.map(32, 32).flatLand(14).ownAll().pathLine({ 8, 12 }, { 16, 12 }).fenceRect({ 9, 13 }, { 15, 19 });
    builder.animal({ 11, 16 }).animal({ 12, 16 });
    auto result = builder.finish();
    ASSERT_TRUE(result.success) << result.error;
    // The first daily pass gives the spawned pair their young-adult lifecycle (female first).
    tickDays(1);
    std::vector<Zoo::Animal*> animals;
    for (auto* animal : EntityList<Zoo::Animal>())
        animals.push_back(animal);
    ASSERT_EQ(animals.size(), 2u);
    animals[0]->litter = 2;
    animals[0]->pregnancyDays = 4;
    animals[1]->ageDays = 3;

    auto& engine = static_cast<Scripting::ScriptEngine&>(context->GetScriptEngine());
    if (engine.GetContext() == nullptr)
        engine.Initialise();
    JSContext* ctx = engine.GetContext();
    const std::string code = R"js(
        (function () {
            var all = map.getAllEntities("animal");
            return JSON.stringify(all.map(function (a) {
                return { sex: a.sex, age: a.age, stage: a.stage, pregnant: a.pregnant };
            }));
        })()
    )js";
    JSValue value = JS_Eval(ctx, code.c_str(), code.size(), "<zoo-lifecycle-test>", JS_EVAL_TYPE_GLOBAL);
    ASSERT_FALSE(JS_IsException(value));
    const char* text = JS_ToCString(ctx, value);
    ASSERT_NE(text, nullptr);
    const std::string json = text;
    JS_FreeCString(ctx, text);
    JS_FreeValue(ctx, value);

    const auto age = std::to_string(animals[0]->ageDays);
    EXPECT_EQ(
        json,
        R"([{"sex":"female","age":)" + age + R"(,"stage":"adult","pregnant":true},)"
        R"({"sex":"male","age":3,"stage":"juvenile","pregnant":false}])");
}

// M11 (D-2115): plugins read an animal's condition ("none"/"ill"/"injured") and its days loose.
TEST_F(ZooScripting, AnimalCareProperties)
{
    seed();
    auto builder = Zoo::ScriptedParkBuilder(gameState(), *context);
    builder.map(32, 32).flatLand(14).ownAll().pathLine({ 8, 12 }, { 16, 12 }).fenceRect({ 9, 13 }, { 15, 19 });
    builder.animal({ 11, 16 }).animal({ 12, 16 });
    auto result = builder.finish();
    ASSERT_TRUE(result.success) << result.error;
    tick(1);
    std::vector<Zoo::Animal*> animals;
    for (auto* animal : EntityList<Zoo::Animal>())
        animals.push_back(animal);
    ASSERT_EQ(animals.size(), 2u);
    animals[0]->condition = Zoo::AnimalCondition::ill;
    animals[0]->escapedDays = 0;
    animals[1]->condition = Zoo::AnimalCondition::none;
    animals[1]->escapedDays = 3;

    auto& engine = static_cast<Scripting::ScriptEngine&>(context->GetScriptEngine());
    if (engine.GetContext() == nullptr)
        engine.Initialise();
    JSContext* ctx = engine.GetContext();
    const std::string code = R"js(
        (function () {
            var all = map.getAllEntities("animal");
            return JSON.stringify(all.map(function (a) {
                return { condition: a.condition, escapedDays: a.escapedDays };
            }));
        })()
    )js";
    JSValue value = JS_Eval(ctx, code.c_str(), code.size(), "<zoo-care-test>", JS_EVAL_TYPE_GLOBAL);
    ASSERT_FALSE(JS_IsException(value));
    const char* text = JS_ToCString(ctx, value);
    ASSERT_NE(text, nullptr);
    const std::string json = text;
    JS_FreeCString(ctx, text);
    JS_FreeValue(ctx, value);

    EXPECT_EQ(json, R"([{"condition":"ill","escapedDays":0},{"condition":"none","escapedDays":3}])");
}

// M9: a plugin may leave out animalplace's sex; the animal then gets the rarer sex in its pen (D-1904), as from the
// toolbar. CreateGameAction is what context.executeAction calls; its error flag is "Invalid action parameters.".
TEST_F(ZooScripting, AnimalPlaceWithoutSexAssignsOne)
{
    seed();
    auto builder = Zoo::ScriptedParkBuilder(gameState(), *context);
    builder.map(32, 32).flatLand(14).ownAll().pathLine({ 8, 12 }, { 16, 12 }).fenceRect({ 9, 13 }, { 15, 19 });
    auto result = builder.finish();
    ASSERT_TRUE(result.success) << result.error;
    auto& objectManager = context->GetObjectManager();
    ASSERT_NE(objectManager.LoadObject("zoo.animal.capybara"), nullptr);
    const auto species = objectManager.GetLoadedObjectEntryIndex("zoo.animal.capybara");

    auto& engine = static_cast<Scripting::ScriptEngine&>(context->GetScriptEngine());
    if (engine.GetContext() == nullptr)
        engine.Initialise();
    JSContext* ctx = engine.GetContext();
    std::vector<Zoo::AnimalSex> placed;
    for (const auto tileX : { 11, 12 })
    {
        const auto code = "({ x: " + std::to_string(tileX * kCoordsXYStep) + ", y: " + std::to_string(16 * kCoordsXYStep)
            + ", species: " + std::to_string(species) + " })";
        JSValue args = JS_Eval(ctx, code.c_str(), code.size(), "<zoo-animalplace-test>", JS_EVAL_TYPE_GLOBAL);
        ASSERT_FALSE(JS_IsException(args));
        auto [action, invalid] = engine.CreateGameAction(ctx, "animalplace", args, "test");
        JS_FreeValue(ctx, args);
        ASSERT_NE(action, nullptr);
        ASSERT_FALSE(invalid) << "animalplace without sex is refused as invalid parameters";

        gInUpdateCode = true;
        const auto placeResult = GameActions::Execute(action.get(), gameState());
        gInUpdateCode = false;
        ASSERT_EQ(placeResult.error, GameActions::Status::ok) << placeResult.getErrorMessage();
    }
    for (const auto* animal : EntityList<Zoo::Animal>())
        placed.push_back(animal->sex);
    EXPECT_EQ(placed, (std::vector<Zoo::AnimalSex>{ Zoo::AnimalSex::female, Zoo::AnimalSex::male }));
}
#endif
