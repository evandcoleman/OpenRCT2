/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalMotionTrace.h"
#include "ZooExhibitFixture.h"

#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/zoo/actions/AnimalHolds.h>
#include <openrct2/zoo/actions/AnimalMoveAction.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/lifecycle/AnimalLifecycle.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;
using GameActions::Status;

namespace
{
    constexpr TileCoordsXY kPenAMin{ 4, 4 };
    constexpr TileCoordsXY kPenAMax{ 7, 7 };
    constexpr TileCoordsXY kPenBMin{ 12, 4 };
    constexpr TileCoordsXY kPenBMax{ 15, 7 };
    constexpr TileCoordsXY kAviaryMin{ 4, 10 };
    constexpr TileCoordsXY kAviaryMax{ 9, 14 };
} // namespace

/**
 * Two steel pens side by side (A and B) and a net aviary below them, a footpath along y = 3 and the capybara loaded.
 */
class ZooAnimalMove : public ZooAnimalFixture
{
protected:
    void SetUp() override
    {
        ZooAnimalFixture::SetUp();
        auto result = ScriptedParkBuilder(gameState(), *context)
                          .map(20, 20)
                          .flatLand(14)
                          .ownAll()
                          .pathLine({ 3, 3 }, { 16, 3 })
                          .fenceRect(kPenAMin, kPenAMax, kSteelFenceId)
                          .fenceRect(kPenBMin, kPenBMax, kSteelFenceId)
                          .fenceRect(kAviaryMin, kAviaryMax, kNetWallId)
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
        penA = encloseAround({ 5, 5 });
        penB = encloseAround({ 13, 5 });
        ASSERT_FALSE(penA.IsNull());
        ASSERT_FALSE(penB.IsNull());
        ASSERT_NE(penA, penB);
    }

    EnclosureId penA = EnclosureId::GetNull();
    EnclosureId penB = EnclosureId::GetNull();

    GameActions::Result run(const AnimalMoveAction& action)
    {
        gInUpdateCode = true;
        auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        return result;
    }

    GameActions::Result pickUp(const Animal& animal)
    {
        return run(AnimalMoveAction(AnimalMoveStep::pickUp, animal.id));
    }

    GameActions::Result place(const Animal& animal, const TileCoordsXY& tile)
    {
        return run(AnimalMoveAction(AnimalMoveStep::place, animal.id, tile.toCoordsXY()));
    }

    GameActions::Result cancel(const Animal& animal)
    {
        return run(AnimalMoveAction(AnimalMoveStep::cancel, animal.id));
    }

    StringId messageOf(const GameActions::Result& result)
    {
        return std::get<StringId>(result.errorMessage);
    }

    // A capybara in pen A with every field a move must keep set to something other than its default.
    Animal* spawnMarked()
    {
        auto* animal = spawnAnimal({ 5, 5 }, penA);
        animal->sex = AnimalSex::male;
        animal->ageDays = 321;
        animal->lifespanDays = 4000;
        animal->health = 200;
        animal->fullness = 150;
        animal->litter = 2;
        animal->pregnancyDays = 11;
        animal->breedCooldownDays = 5;
        animal->birthDate = 7;
        return animal;
    }

    size_t animalsIn(EnclosureId pen)
    {
        size_t count = 0;
        for (const auto* animal : EntityList<Animal>())
            count += animal->enclosure == pen ? 1 : 0;
        return count;
    }
};

TEST_F(ZooAnimalMove, MovesAnAnimalToAnotherPenKeepingWhoItIs)
{
    auto* animal = spawnMarked();
    auto* resident = spawnAnimal({ 13, 5 }, penB);
    const auto id = animal->id;
    tick(1);
    const auto stressBefore = animal->stress;
    const auto healthBefore = animal->health;
    const auto fullnessBefore = animal->fullness;

    ASSERT_EQ(pickUp(*animal).error, Status::ok);
    ASSERT_EQ(place(*animal, { 14, 6 }).error, Status::ok);

    auto* moved = gameState().entities.getEntity<Animal>(id);
    ASSERT_EQ(moved, animal) << "the same entity, not a copy";
    EXPECT_FALSE(moved->isHeld());
    EXPECT_EQ(moved->getLocation(), tileCentre({ 14, 6 }));
    EXPECT_EQ(moved->enclosure, penB);
    EXPECT_EQ(moved->state, AnimalState::idle);
    EXPECT_EQ(moved->sex, AnimalSex::male);
    EXPECT_EQ(moved->ageDays, 321);
    EXPECT_EQ(moved->lifespanDays, 4000);
    EXPECT_EQ(moved->health, healthBefore);
    EXPECT_EQ(moved->fullness, fullnessBefore);
    EXPECT_EQ(moved->litter, 2);
    EXPECT_EQ(moved->pregnancyDays, 11);
    EXPECT_EQ(moved->breedCooldownDays, 5);
    EXPECT_EQ(moved->birthDate, 7u);
    EXPECT_EQ(moved->stress, stressBefore + kAnimalMoveStress) << "a move is stressful";

    // It counts in the new pen, which breeding and the social needs read, and no longer in the old one.
    tick(1);
    EXPECT_EQ(animalsIn(penB), 2u);
    EXPECT_EQ(animalsIn(penA), 0u);
    EXPECT_EQ(moved->enclosure, GetZooState(gameState()).enclosures.findByTile({ 14, 6 }).value());
    EXPECT_EQ(resident->enclosure, moved->enclosure);
    EXPECT_EQ(SexForNewcomer(moved->enclosure, capybara), AnimalSex::female)
        << "the new pen's breeding group has a male now, so the next arrival is female";
}

TEST_F(ZooAnimalMove, StressBuildsMoveAfterMoveAndStopsAtItsCeiling)
{
    auto* animal = spawnMarked();
    spawnAnimal({ 13, 5 }, penB);
    for (int32_t i = 0; i < 6; i++)
    {
        ASSERT_EQ(pickUp(*animal).error, Status::ok);
        ASSERT_EQ(place(*animal, i % 2 == 0 ? TileCoordsXY{ 14, 6 } : TileCoordsXY{ 5, 5 }).error, Status::ok);
    }
    EXPECT_EQ(animal->stress, kMaxStress);
    EXPECT_LT(animal->welfareBreakdown().welfare, ComputeWelfare(animal->needs(), 0).welfare) << "stress shows in welfare";
}

TEST_F(ZooAnimalMove, AHeldAnimalIsOutOfTheWorldAndFrozen)
{
    auto* animal = spawnMarked();
    tick(1);
    const auto before = *animal;

    ASSERT_EQ(pickUp(*animal).error, Status::ok);
    EXPECT_TRUE(animal->isHeld());
    tick(400);

    EXPECT_EQ(animal->getLocation(), before.getLocation());
    EXPECT_EQ(animal->state, before.state);
    EXPECT_EQ(animal->stateTimer, before.stateTimer);
    EXPECT_EQ(animal->fullness, before.fullness);
    EXPECT_EQ(animal->thirst, before.thirst);
    EXPECT_EQ(animal->stress, before.stress) << "picking up costs nothing; only a drop is a move";
}

TEST_F(ZooAnimalMove, ADropInTheWrongKindOfExhibitIsRefusedAndTheAnimalStaysPickedUp)
{
    auto* animal = spawnMarked();
    tick(1);
    ASSERT_EQ(pickUp(*animal).error, Status::ok);

    // The same refusal a purchase of a capybara there would get.
    const auto purchase = GameActions::Query(
        std::make_unique<AnimalPlaceAction>(TileCoordsXY{ 6, 12 }.toCoordsXY(), capybara).get(), gameState());
    ASSERT_NE(purchase.error, Status::ok);
    const auto result = place(*animal, { 6, 12 });
    EXPECT_EQ(result.error, purchase.error);
    EXPECT_EQ(messageOf(result), messageOf(purchase));

    EXPECT_TRUE(animal->isHeld()) << "a refused drop leaves it in the player's hand";
    EXPECT_EQ(animal->enclosure, penA);
    EXPECT_EQ(animal->getLocation(), tileCentre({ 5, 5 }));
    EXPECT_EQ(animal->stress, 0);

    // And it can still go somewhere valid afterwards.
    EXPECT_EQ(place(*animal, { 13, 5 }).error, Status::ok);
    EXPECT_EQ(animal->enclosure, GetZooState(gameState()).enclosures.findByTile({ 13, 5 }).value());
    EXPECT_NE(animal->enclosure, penA);
}

struct RefusedDrop
{
    const char* name;
    TileCoordsXY tile;
    StringId message; // kStringIdNone: only that it is refused
};

class ZooAnimalMoveRefusals : public ZooAnimalMove, public testing::WithParamInterface<RefusedDrop>
{
};

TEST_P(ZooAnimalMoveRefusals, TheDropGetsTheSameRefusalAsPlacingOne)
{
    auto* animal = spawnMarked();
    ASSERT_EQ(pickUp(*animal).error, Status::ok);

    const auto result = place(*animal, GetParam().tile);

    EXPECT_NE(result.error, Status::ok);
    if (GetParam().message != kStringIdNone)
        EXPECT_EQ(messageOf(result), GetParam().message);
    EXPECT_TRUE(animal->isHeld());
    EXPECT_EQ(animal->getLocation(), tileCentre({ 5, 5 }));
    EXPECT_EQ(animal->stress, 0);
}

INSTANTIATE_TEST_SUITE_P(
    ZooMoveTiles, ZooAnimalMoveRefusals,
    testing::Values(
        RefusedDrop{ "OpenLand", { 18, 18 }, STR_ZOO_AREA_NOT_ENCLOSED },
        RefusedDrop{ "FootpathBesideAPen", { 13, 3 }, STR_ZOO_ENCLOSURE_HAS_PATH },
        RefusedDrop{ "OffTheMap", { 400, 400 }, kStringIdNone }),
    [](const testing::TestParamInfo<RefusedDrop>& info) { return std::string(info.param.name); });

TEST_F(ZooAnimalMove, CancellingPutsTheAnimalBackExactlyWhereItWas)
{
    auto* animal = spawnMarked();
    tick(30);
    const auto before = *animal;

    ASSERT_EQ(pickUp(*animal).error, Status::ok);
    tick(250);
    ASSERT_EQ(cancel(*animal).error, Status::ok);

    EXPECT_FALSE(animal->isHeld());
    EXPECT_EQ(animal->getLocation(), before.getLocation());
    EXPECT_EQ(animal->orientation, before.orientation);
    EXPECT_EQ(animal->enclosure, penA);
    EXPECT_EQ(animal->state, before.state);
    EXPECT_EQ(animal->anim, before.anim);
    EXPECT_EQ(animal->stress, before.stress) << "a cancel is not a move";

    // It carries on with its day: within a few hundred ticks something about it changes again.
    tick(600);
    const bool carriedOn = animal->state != before.state || animal->getLocation() != before.getLocation()
        || animal->fullness != before.fullness;
    EXPECT_TRUE(carriedOn);
}

TEST_F(ZooAnimalMove, CancellingAnAnimalThatIsNotPickedUpDoesNothing)
{
    auto* animal = spawnMarked();
    EXPECT_EQ(cancel(*animal).error, Status::ok);
    EXPECT_FALSE(animal->isHeld());
}

struct BlockedState
{
    const char* name;
    AnimalState state;
    bool hasCarer;
    Animal::PickupBlock block;
    StringId message;
};

class ZooAnimalMoveBlocked : public ZooAnimalMove, public testing::WithParamInterface<BlockedState>
{
};

TEST_P(ZooAnimalMoveBlocked, AnAnimalInAnEncounterOrCareCannotBePickedUp)
{
    auto* animal = spawnMarked();
    animal->state = GetParam().state;
    animal->carerId = GetParam().hasCarer ? EntityId::FromUnderlying(5) : EntityId::GetNull();
    ASSERT_EQ(animal->pickupBlock(), GetParam().block);

    const AnimalMoveAction action(AnimalMoveStep::pickUp, animal->id);
    const auto query = GameActions::Query(&action, gameState());
    EXPECT_EQ(query.error, Status::disallowed);
    EXPECT_EQ(messageOf(query), GetParam().message);

    EXPECT_NE(run(action).error, Status::ok);
    EXPECT_FALSE(animal->isHeld());
}

INSTANTIATE_TEST_SUITE_P(
    ZooMoveStates, ZooAnimalMoveBlocked,
    testing::Values(
        BlockedState{ "WalkingToAnEncounter", AnimalState::goingToGuest, false, Animal::PickupBlock::encounter, STR_ZOO_MOVE_BLOCKED_ENCOUNTER },
        BlockedState{ "MeetingAGuest", AnimalState::meeting, false, Animal::PickupBlock::encounter, STR_ZOO_MOVE_BLOCKED_ENCOUNTER },
        BlockedState{ "BeingTreatedByAVet", AnimalState::beingTreated, true, Animal::PickupBlock::care, STR_ZOO_MOVE_BLOCKED_CARE },
        BlockedState{ "SedatedByAKeeper", AnimalState::sedated, true, Animal::PickupBlock::care, STR_ZOO_MOVE_BLOCKED_CARE },
        BlockedState{ "LedHomeByAKeeper", AnimalState::led, true, Animal::PickupBlock::care, STR_ZOO_MOVE_BLOCKED_CARE },
        BlockedState{ "ClaimedByACarerOnTheWay", AnimalState::idle, true, Animal::PickupBlock::care, STR_ZOO_MOVE_BLOCKED_CARE }),
    [](const testing::TestParamInfo<BlockedState>& info) { return std::string(info.param.name); });

TEST_F(ZooAnimalMove, StepsThatDoNotFitTheAnimalsStateAreRefused)
{
    auto* animal = spawnMarked();

    // Dropping what was never picked up.
    EXPECT_EQ(place(*animal, { 13, 5 }).error, Status::disallowed);
    EXPECT_EQ(animal->enclosure, penA);

    // Two players picking up the same animal: the second is told it is taken.
    ASSERT_EQ(pickUp(*animal).error, Status::ok);
    const auto second = pickUp(*animal);
    EXPECT_EQ(second.error, Status::disallowed);
    EXPECT_EQ(messageOf(second), STR_ZOO_ANIMAL_ALREADY_HELD);

    // An animal that is gone.
    const auto gone = animal->id;
    animal->remove(gameState());
    EXPECT_EQ(run(AnimalMoveAction(AnimalMoveStep::pickUp, gone)).error, Status::invalidParameters);
    EXPECT_EQ(run(AnimalMoveAction(AnimalMoveStep::place, gone, TileCoordsXY{ 13, 5 }.toCoordsXY())).error, Status::invalidParameters);
    EXPECT_EQ(run(AnimalMoveAction(AnimalMoveStep::cancel, gone)).error, Status::invalidParameters);
}

TEST_F(ZooAnimalMove, AnAnimalLoadedFromAParkSavedMidPickupIsPutBack)
{
    auto* animal = spawnMarked();
    ASSERT_EQ(pickUp(*animal).error, Status::ok);

    animal->sanitiseLoaded(false);

    EXPECT_FALSE(animal->isHeld()) << "a file cannot carry the player's hand";

    animal->pickUp();
    animal->sanitiseLoaded(true);
    EXPECT_TRUE(animal->isHeld()) << "the map a server sends keeps it";
}

TEST_F(ZooAnimalMove, TheStepsSurviveNetworkSerialisation)
{
    auto* animal = spawnMarked();
    const AnimalMoveAction original(AnimalMoveStep::pickUp, animal->id);

    auto copy = GameActions::Clone(&original);
    ASSERT_EQ(copy->GetType(), GameCommand::moveAnimal);
    gInUpdateCode = true;
    ASSERT_EQ(GameActions::Execute(copy.get(), gameState()).error, Status::ok);
    gInUpdateCode = false;
    EXPECT_TRUE(animal->isHeld());

    const AnimalMoveAction drop(AnimalMoveStep::place, animal->id, TileCoordsXY{ 13, 5 }.toCoordsXY());
    auto dropCopy = GameActions::Clone(&drop);
    gInUpdateCode = true;
    ASSERT_EQ(GameActions::Execute(dropCopy.get(), gameState()).error, Status::ok);
    gInUpdateCode = false;
    EXPECT_EQ(animal->enclosure, penB);
    EXPECT_EQ(animal->getLocation(), tileCentre({ 13, 5 }));
}

namespace
{
    // What a player (or a recording of one) sees of an animal each tick: where it stands and whether it is drawn.
    struct MoveSample
    {
        uint32_t tick{};
        CoordsXYZ position;
        bool shown{};
    };

    // The animal is shown, then hidden for one unbroken run, then shown again: never a flicker, and the only jump
    // in position is the one the drop makes. Returns what broke it.
    std::vector<std::string> MoveTraceViolations(const std::vector<MoveSample>& trace, int32_t maxStepPerTick)
    {
        std::vector<std::string> violations;
        int32_t hiddenRuns = 0;
        int32_t jumps = 0;
        for (size_t i = 0; i < trace.size(); i++)
        {
            const auto tick = std::to_string(trace[i].tick);
            if (i == 0)
                continue;
            if (!trace[i].shown && trace[i - 1].shown)
                hiddenRuns++;
            const auto step = std::abs(trace[i].position.x - trace[i - 1].position.x)
                + std::abs(trace[i].position.y - trace[i - 1].position.y);
            if (!trace[i].shown && step != 0)
                violations.push_back("moved while hidden at tick " + tick);
            if (trace[i].shown && !trace[i - 1].shown && step != 0)
                jumps++;
            else if (trace[i].shown && trace[i - 1].shown && step > maxStepPerTick)
                violations.push_back("jumped " + std::to_string(step) + " units while shown at tick " + tick);
        }
        if (hiddenRuns != 1)
            violations.push_back("hidden in " + std::to_string(hiddenRuns) + " runs, expected 1");
        if (jumps != 1)
            violations.push_back(std::to_string(jumps) + " jumps on reappearing, expected 1");
        if (!trace.empty() && !trace.front().shown)
            violations.push_back("hidden at the start");
        if (!trace.empty() && !trace.back().shown)
            violations.push_back("hidden at the end");
        return violations;
    }
} // namespace

TEST(ZooAnimalMoveTraceInvariant, FlagsAnAnimalThatTeleportsWithoutBeingPickedUp)
{
    // Synthetic: shown at A, shown at B one tick later.
    std::vector<MoveSample> trace;
    for (uint32_t t = 0; t < 10; t++)
        trace.push_back({ t, { t < 5 ? 100 : 900, 100, 0 }, true });
    EXPECT_FALSE(MoveTraceViolations(trace, 2).empty());

    // Synthetic: flickers hidden twice.
    trace.clear();
    for (uint32_t t = 0; t < 10; t++)
        trace.push_back({ t, { 100, 100, 0 }, t != 3 && t != 6 });
    EXPECT_FALSE(MoveTraceViolations(trace, 2).empty());
}

TEST_F(ZooAnimalMove, ThePickUpIsTheOnlyTimeTheAnimalVanishesAndTheDropTheOnlyTimeItJumps)
{
    auto* animal = spawnMarked();
    std::vector<MoveSample> trace;
    uint32_t t = 0;
    const auto sample = [&] {
        trace.push_back({ t++, animal->getLocation(), !animal->isHeld() && animal->x != kLocationNull });
    };
    const auto ticks = [&](uint32_t count) {
        for (uint32_t i = 0; i < count; i++)
        {
            tick(1);
            sample();
        }
    };

    sample();
    ticks(120);
    ASSERT_EQ(pickUp(*animal).error, Status::ok);
    sample();
    ticks(80);
    ASSERT_EQ(place(*animal, { 14, 6 }).error, Status::ok);
    sample();
    ticks(120);

    // A capybara walks 0.23 tiles a second (kCapybaraTicksPerTile): well under 2 units a tick.
    const auto violations = MoveTraceViolations(trace, 2);
    EXPECT_TRUE(violations.empty()) << violations.front();
    EXPECT_EQ(trace.back().position.x / 32, 14 + 0) << "it ended in the new pen";
}

namespace
{
    Network::Mode sMode = Network::Mode::none;
    Network::Mode ProbedMode()
    {
        return sMode;
    }

    // Reads the park a server would send as a joining client does, or as a single-player load.
    struct ScopedMode
    {
        explicit ScopedMode(Network::Mode mode)
        {
            sMode = mode;
            SetNetworkModeProbe(&ProbedMode);
        }
        ~ScopedMode()
        {
            SetNetworkModeProbe(nullptr);
        }
    };
} // namespace

// A host loading a save while hosting reads it in server mode with no hold records (the modules were reset), so a held
// animal would have no owner to release it: only a joining client keeps the hold.
TEST(ZooAnimalHoldPolicy, OnlyAJoiningClientKeepsAHeldAnimalOnLoad)
{
    EXPECT_FALSE(HoldSurvivesLoadIn(Network::Mode::none));
    EXPECT_FALSE(HoldSurvivesLoadIn(Network::Mode::server));
    EXPECT_TRUE(HoldSurvivesLoadIn(Network::Mode::client));
}

TEST_F(ZooAnimalMove, TheMapAServerSendsAJoiningClientKeepsAnAnimalHeldAndFrozen)
{
    auto* animal = spawnMarked();
    tick(1);
    ASSERT_EQ(pickUp(*animal).error, Status::ok);
    const auto id = animal->id;
    const auto where = animal->getLocation();
    MemoryStream map;
    ParkFileExporter().Export(getGameState(), map, kParkFileNetCompressionLevel);
    map.SetPosition(0);

    {
        ScopedMode asClient(Network::Mode::client);
        ASSERT_TRUE(context->LoadParkFromStream(&map, ""));
    }

    auto* joined = gameState().entities.getEntity<Animal>(id);
    ASSERT_NE(joined, nullptr);
    EXPECT_TRUE(joined->isHeld()) << "the server's animal is still held, and the flag is checksummed";
    tick(200);
    EXPECT_EQ(joined->getLocation(), where) << "the client does not update what the server does not";
}

TEST_F(ZooAnimalMove, ASinglePlayerLoadPutsAHeldAnimalBack)
{
    auto* animal = spawnMarked();
    tick(1);
    ASSERT_EQ(pickUp(*animal).error, Status::ok);
    const auto id = animal->id;
    MemoryStream saved;
    ParkFileExporter().Export(getGameState(), saved, kParkFileNetCompressionLevel);
    saved.SetPosition(0);

    {
        ScopedMode alone(Network::Mode::none);
        ASSERT_TRUE(context->LoadParkFromStream(&saved, ""));
    }

    auto* loaded = gameState().entities.getEntity<Animal>(id);
    ASSERT_NE(loaded, nullptr);
    EXPECT_FALSE(loaded->isHeld());
}

class ZooAnimalMoveHolds : public ZooAnimalMove
{
protected:
    GameActions::Result runAs(int32_t player, AnimalMoveStep step, const Animal& animal, const TileCoordsXY& tile = {})
    {
        AnimalMoveAction action(step, animal.id, tile.toCoordsXY());
        action.SetPlayer(Network::PlayerId_t{ player });
        return run(action);
    }

    void release(int32_t player)
    {
        gInUpdateCode = true;
        ReleaseHoldsOf(gameState(), player);
        gInUpdateCode = false;
    }

    std::vector<AnimalHold> holds()
    {
        return GetZooState(gameState()).animalHolds;
    }
};

TEST_F(ZooAnimalMoveHolds, ADisconnectedPlayersAnimalsGoBackAndOthersKeepTheirs)
{
    auto* mine = spawnMarked();
    auto* theirs = spawnAnimal({ 6, 6 }, penA);
    tick(1);
    const auto where = mine->getLocation();
    ASSERT_EQ(runAs(3, AnimalMoveStep::pickUp, *mine).error, Status::ok);
    ASSERT_EQ(runAs(4, AnimalMoveStep::pickUp, *theirs).error, Status::ok);

    release(3);

    EXPECT_FALSE(mine->isHeld()) << "put back, not stranded";
    EXPECT_EQ(mine->getLocation(), where);
    EXPECT_TRUE(theirs->isHeld()) << "another player's hold is theirs";
    EXPECT_EQ(holds(), std::vector<AnimalHold>({ { 4, theirs->id } }));
    EXPECT_EQ(pickUp(*mine).error, Status::ok) << "and it can be picked up again";

    release(3);
    release(3);
    EXPECT_TRUE(theirs->isHeld()) << "releasing a player with nothing held changes nothing";
}

TEST_F(ZooAnimalMoveHolds, ADropOrACancelEndsTheHold)
{
    auto* animal = spawnMarked();
    spawnAnimal({ 13, 5 }, penB);
    ASSERT_EQ(runAs(3, AnimalMoveStep::pickUp, *animal).error, Status::ok);
    EXPECT_EQ(holds().size(), 1u);
    ASSERT_EQ(runAs(3, AnimalMoveStep::place, *animal, { 14, 6 }).error, Status::ok);
    EXPECT_TRUE(holds().empty());

    ASSERT_EQ(runAs(3, AnimalMoveStep::pickUp, *animal).error, Status::ok);
    ASSERT_EQ(runAs(3, AnimalMoveStep::cancel, *animal).error, Status::ok);
    EXPECT_TRUE(holds().empty());

    release(3);
    EXPECT_FALSE(animal->isHeld());
}

TEST_F(ZooAnimalMoveHolds, AnAnimalSoldWhileHeldLeavesNothingToRelease)
{
    auto* animal = spawnMarked();
    ASSERT_EQ(runAs(3, AnimalMoveStep::pickUp, *animal).error, Status::ok);
    animal->remove(gameState());

    release(3);

    EXPECT_TRUE(holds().empty());
}
