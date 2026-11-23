/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M21a: an otter swims. Scripted legs across a deep pool, recorded per tick and checked against absolute facts (the
// pool's surface is the ground around it, the animation is swim exactly where the water is deep) and the permanent
// motion invariants (AnimalMotionInvariants.h). A walker never enters the deep.

#include "AnimalMotionInvariants.h"
#include "ZooExhibitFixture.h"

#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/Game.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <openrct2/zoo/welfare/Habitat.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kLevelZ = 14 * kCoordsZStep; // flatLand(14): the ground, and the surface of the dug pool
    constexpr uint32_t kLegTicks = 2400;

    AnimalMotionSample Sample(uint32_t tick, CoordsXYZ position, bool visible, AnimalAnimation anim)
    {
        return { tick, position, visible, AnimalState::roaming, anim, 0 };
    }
} // namespace

// The invariants must fail where they should before they are trusted on a real trace.
TEST(ZooMotionInvariants, ASyntheticTeleportBreaksEveryCheck)
{
    const MotionBounds bounds{ 2, kMaxZStepPerTick };
    const auto level = [](uint32_t tick, int32_t x) { return Sample(tick, { x, 40, kLevelZ }, true, AnimalAnimation::walk); };
    AnimalMotionTrace clean{ level(0, 100), level(1, 101), level(2, 102) };
    EXPECT_TRUE(MotionViolations(clean, bounds).empty());

    auto jumped = clean;
    jumped[2].position.x = 140;
    EXPECT_EQ(MotionViolations(jumped, bounds).size(), 1u) << "a 38-unit step";

    auto lifted = clean;
    lifted[2].position.z += 40;
    EXPECT_EQ(MotionViolations(lifted, bounds).size(), 1u) << "a 40-unit jump up";

    auto hidden = clean;
    hidden[1].visible = false;
    EXPECT_EQ(MotionViolations(hidden, bounds).size(), 1u) << "hidden for a tick";

    const auto deep = [](const AnimalMotionSample& s) { return s.position.x >= 100; };
    EXPECT_FALSE(MediumViolations(clean, deep).empty()) << "walking in deep water";
    auto idleInDeep = clean;
    for (auto& s : idleInDeep)
        s.anim = AnimalAnimation::idle;
    EXPECT_FALSE(MediumViolations(idleInDeep, deep).empty()) << "standing idle on deep water";
    auto swimOnLand = clean;
    for (auto& s : swimOnLand)
        s.anim = AnimalAnimation::swim;
    EXPECT_FALSE(MediumViolations(swimOnLand, [](const AnimalMotionSample&) { return false; }).empty());
    auto switchMidPool = clean;
    switchMidPool[2].anim = AnimalAnimation::swim;
    EXPECT_FALSE(MediumViolations(switchMidPool, deep).empty()) << "swim from walk with the water unchanged";
}

class ZooOtterSwim : public ZooExhibitFixture
{
protected:
    ObjectEntryIndex otter = kObjectEntryIndexNull;
    EntityId animalId = EntityId::GetNull();

    void SetUp() override
    {
        ZooExhibitFixture::SetUp();
        buildWaterExhibit(2);
    }

    void housed(std::string_view speciesId, const TileCoordsXY& start)
    {
        otter = loadSpeciesObject(speciesId);
        ASSERT_NE(otter, kObjectEntryIndexNull);
        const auto pen = encloseAround(start);
        ASSERT_FALSE(pen.IsNull());
        auto* animal = spawnAnimal(start, pen, otter);
        ASSERT_NE(animal, nullptr);
        animalId = animal->id;
        tick(1);
    }

    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }

    bool inPool(const AnimalMotionSample& s) const
    {
        const TileCoordsXY tile{ CoordsXY{ s.position.x, s.position.y } };
        return tile.x >= kPoolMin.x && tile.x <= kPoolMax.x && tile.y >= kPoolMin.y && tile.y <= kPoolMax.y;
    }

    // Sends the animal roaming to `tile`'s centre and records until it stops, kept fed and watered so nothing else
    // interrupts the leg.
    void leg(const TileCoordsXY& tile, AnimalMotionTrace& trace)
    {
        auto& a = animal();
        a.state = AnimalState::roaming;
        a.subState = 0;
        a.stateTimer = 0;
        a.destination = centreOf(tile);
        const AnimalMotionSample here = SampleOf(0, a);
        a.anim = inPool(here) ? AnimalAnimation::swim : AnimalAnimation::walk;
        a.frame = 0;
        const auto start = trace.empty() ? 0u : trace.back().tick;
        if (trace.empty())
            trace.push_back(SampleOf(start, a));
        for (uint32_t i = 1; i <= kLegTicks; i++)
        {
            animal().fullness = Animal::kMaxNeed;
            animal().thirst = Animal::kMaxNeed;
            tick(1);
            trace.push_back(SampleOf(start + i, animal()));
            if (animal().state != AnimalState::roaming)
                break;
        }
    }

    static int32_t FastestStep(const AnimalSpecies& species)
    {
        return 2 * species.gaits.maxStepPerTick(); // both axes, for the bound on |dx| + |dy|
    }

    const AnimalSpecies& species()
    {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(otter)->getSpecies();
    }
};

TEST_F(ZooOtterSwim, SwimsAcrossTheDeepPoolAndWalksBackOutWithoutATeleport)
{
    housed(kOtterId, { 4, 6 });
    AnimalMotionTrace trace;
    leg({ 8, 6 }, trace); // through (5,6) .. (8,6): all pool
    leg({ 4, 6 }, trace); // and out again

    const auto isDeep = [this](const AnimalMotionSample& s) { return inPool(s); };
    EXPECT_EQ(FirstOf(MotionViolations(trace, { FastestStep(species()) })), "") << "no teleports";
    EXPECT_EQ(FirstOf(MediumViolations(trace, isDeep)), "") << "swim exactly where it is deep";
    for (const auto& s : trace)
        ASSERT_EQ(s.position.z, kLevelZ) << "the pool's surface is the ground around it, at tick " << s.tick;

    const auto swimming = std::count_if(trace.begin(), trace.end(), [](const auto& s) { return s.anim == AnimalAnimation::swim; });
    EXPECT_GT(swimming, 100) << "it crossed four tiles of pool and back by swimming";
    EXPECT_EQ(animal().state, AnimalState::idle) << "the second leg ended on land and it paused";
    const TileCoordsXY end{ CoordsXY{ animal().x, animal().y } };
    EXPECT_EQ(end, TileCoordsXY(4, 6));
}

// A roam can end in mid-pool, and the otter pauses there: it treads water in its swim pose rather than standing on
// the surface in a land pose (M21b, D-3121).
TEST_F(ZooOtterSwim, AnOtterThatStopsInThePoolTreadsWater)
{
    housed(kOtterId, { 4, 6 });
    AnimalMotionTrace trace;
    leg({ 6, 6 }, trace);
    ASSERT_NE(animal().state, AnimalState::roaming) << "the leg ended";
    ASSERT_TRUE(inPool(trace.back())) << "it stopped in the pool";
    for (uint32_t i = 1; i <= 64; i++)
    {
        animal().fullness = Animal::kMaxNeed;
        animal().thirst = Animal::kMaxNeed;
        tick(1);
        trace.push_back(SampleOf(trace.back().tick + 1, animal()));
    }
    EXPECT_EQ(FirstOf(MediumViolations(trace, [this](const AnimalMotionSample& s) { return inPool(s); })), "");
    EXPECT_EQ(FirstOf(MotionViolations(trace, { FastestStep(species()) })), "");
}

// A vet can treat a patient from the next tile, so a swimmer can be treated, or sedated, where it swims: in the deep it
// keeps the swim pose (a sedated one holds frame 0) rather than standing on the surface (M21b, D-3121).
TEST_F(ZooOtterSwim, AnOtterInCareInThePoolKeepsItsSwimPose)
{
    housed(kOtterId, { 4, 6 });
    AnimalMotionTrace trace;
    leg({ 6, 6 }, trace);
    ASSERT_TRUE(inPool(trace.back()));
    GameActions::StaffHireNewAction hire(true, StaffType::vet, kObjectEntryIndexNull, 0);
    gInUpdateCode = true;
    const auto hired = GameActions::Execute(&hire, gameState());
    gInUpdateCode = false;
    ASSERT_EQ(hired.error, GameActions::Status::ok) << hired.getErrorMessage();
    const auto vetId = hired.getData<GameActions::StaffHireNewActionResult>().StaffEntityId;
    for (const auto care : { AnimalState::beingTreated, AnimalState::sedated })
    {
        // The vet's own entry into care, which gives the idle pose (D-2112).
        if (care == AnimalState::beingTreated)
            animal().holdForTreatment(0);
        else
            animal().sedate();
        animal().carerId = vetId;
        for (uint32_t i = 0; i < 8; i++)
        {
            auto* vet = gameState().entities.getEntity<Staff>(vetId);
            ASSERT_NE(vet, nullptr);
            vet->setState(PeepState::tendingEnclosure); // a working carer, so the care is not released (D-2110)
            vet->subState = static_cast<uint8_t>(EnumValue(PenVisit::TaskKind::treat) << 5);
            tick(1);
            ASSERT_EQ(animal().state, care) << "still in care";
            EXPECT_EQ(animal().anim, AnimalAnimation::swim) << "in the deep, in care " << static_cast<int>(care);
        }
    }
    EXPECT_EQ(animal().frame, 0) << "sedated, it holds frame 0 (D-2112)";
}

TEST_F(ZooOtterSwim, SwimsAtItsSwimGait)
{
    housed(kOtterId, { 4, 6 });
    AnimalMotionTrace trace;
    leg({ 8, 6 }, trace);
    const auto swimGait = UnitsPerTick(0.8); // committed object.json: gaits.swim
    const auto swimming = [](const AnimalMotionSample& s) { return s.state == AnimalState::roaming; };
    EXPECT_GT(std::count_if(trace.begin(), trace.end(), [](const auto& s) { return s.anim == AnimalAnimation::swim; }), 60);
    EXPECT_EQ(FirstOf(GaitSpeedViolations(trace, swimming, swimGait, AnimalAnimation::swim)), "");
}

// D-3654: the pool species cross the deep pool at their swim gait with their own swim frames, exactly where the water is
// deep, and walk out the far side without a teleport. `swimGait` is the committed object.json's gaits.swim.
namespace
{
    constexpr double kPolarBearSwimGait = 0.9;
    constexpr double kHippoSwimGait = 0.4;
    constexpr double kCrocodileSwimGait = 0.7;
} // namespace

class ZooPoolSwimmer : public ZooOtterSwim
{
protected:
    void expectCrossesTheDeepPoolAtItsSwimGait(std::string_view speciesId, double swimGait)
    {
        housed(speciesId, { 4, 6 });
        AnimalMotionTrace trace;
        leg({ 8, 6 }, trace);
        leg({ 4, 6 }, trace);
        EXPECT_EQ(FirstOf(MotionViolations(trace, { FastestStep(species()) })), "") << "no teleports";
        EXPECT_EQ(FirstOf(MediumViolations(trace, [this](const AnimalMotionSample& s) { return inPool(s); })), "")
            << "swim exactly where it is deep";
        for (const auto& s : trace)
            ASSERT_EQ(s.position.z, kLevelZ) << "the pool's surface is the ground around it, at tick " << s.tick;
        EXPECT_GT(std::count_if(trace.begin(), trace.end(), [](const auto& s) { return s.anim == AnimalAnimation::swim; }), 100);
        const auto roaming = [](const AnimalMotionSample& s) { return s.state == AnimalState::roaming; };
        EXPECT_EQ(FirstOf(GaitSpeedViolations(trace, roaming, UnitsPerTick(swimGait), AnimalAnimation::swim)), "")
            << "committed object.json: gaits.swim";
        const TileCoordsXY end{ CoordsXY{ animal().x, animal().y } };
        EXPECT_EQ(end, TileCoordsXY(4, 6)) << "it walked back out";
        for (const auto stage : { LifeStage::adult, LifeStage::juvenile })
        {
            const auto& object = *context->GetObjectManager().GetLoadedObject<AnimalObject>(otter);
            EXPECT_NE(
                object.getRelativeImage(AnimalAnimation::swim, 0, 0, stage),
                object.getRelativeImage(AnimalAnimation::walk, 0, 0, stage))
                << "its own swim frames are drawn, not the walk fallback";
        }
    }
};

TEST_F(ZooPoolSwimmer, APolarBearSwimsAcrossTheDeepPoolAtItsSwimGait)
{
    expectCrossesTheDeepPoolAtItsSwimGait("zoo.animal.polar_bear", kPolarBearSwimGait);
}

TEST_F(ZooPoolSwimmer, AHippoSwimsAcrossTheDeepPoolAtItsSwimGait)
{
    expectCrossesTheDeepPoolAtItsSwimGait("zoo.animal.hippo", kHippoSwimGait);
}

TEST_F(ZooPoolSwimmer, ANileCrocodileSwimsAcrossTheDeepPoolAtItsSwimGait)
{
    expectCrossesTheDeepPoolAtItsSwimGait("zoo.animal.nile_crocodile", kCrocodileSwimGait);
}

TEST_F(ZooOtterSwim, AGroundWalkerSentIntoThePoolStopsAtItsEdge)
{
    housed("zoo.animal.meerkat", { 4, 6 }); // the capybara swims since D-3610
    AnimalMotionTrace trace;
    leg({ 8, 6 }, trace);
    EXPECT_EQ(std::count_if(trace.begin(), trace.end(), [this](const auto& s) { return inPool(s); }), 0)
        << "no meerkat in the deep pool";
    EXPECT_EQ(std::count_if(trace.begin(), trace.end(), [](const auto& s) { return s.anim == AnimalAnimation::swim; }), 0);
    EXPECT_GT(StepBetween(trace.front(), trace.back()), 0) << "it did walk up to the water";
    EXPECT_EQ(FirstOf(MotionViolations(trace, { FastestStep(species()) })), "");
}

TEST_F(ZooOtterSwim, AThirstyOtterSwimsOutToDrinkFromThePool)
{
    housed(kOtterId, { 4, 4 });
    animal().fullness = Animal::kMaxNeed;
    animal().thirst = 0;
    AnimalMotionTrace trace;
    trace.push_back(SampleOf(0, animal()));
    for (uint32_t i = 1; i <= kLegTicks * 2 && animal().state != AnimalState::drinking; i++)
    {
        animal().fullness = Animal::kMaxNeed;
        tick(1);
        trace.push_back(SampleOf(i, animal()));
    }
    ASSERT_EQ(animal().state, AnimalState::drinking);
    EXPECT_TRUE(inPool(SampleOf(0, animal()))) << "it drinks standing in the pool it swam to";
    EXPECT_EQ(FirstOf(MotionViolations(trace, { FastestStep(species()) })), "");
    EXPECT_EQ(FirstOf(MediumViolations(trace, [this](const AnimalMotionSample& s) { return inPool(s); })), "");
}
