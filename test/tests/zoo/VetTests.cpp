/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "SaveReloadCheck.h"
#include "StaffMotionTrace.h"
#include "ZooTestFixture.h"

#include <cstdlib>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/actions/GameActionResult.h>
#include <openrct2/world/Map.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/entity/StaffTypeRegistry.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/peep/PeepAnimations.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalMoveAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <openrct2/zoo/staff/VetBehaviour.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// M11 step 6: the vet treats ill and injured animals through a pen's gate (D-2110).
class ZooVet : public ZooTestFixture
{
protected:
    static constexpr uint32_t kVisitTicks = 6000;
    static constexpr TileCoordsXY kGateInside{ 15, 16 };
    static constexpr TileCoordsXY kGatePath{ 16, 16 };

    // The m1 pen with no keeper, so only vets go in. No daily care rolls and nobody ill to start with, so the only
    // patient is the one a test makes (seed 1 makes a capybara ill on day 1).
    void build()
    {
        auto* module = dynamic_cast<ZooModule*>(context->GetSimModules().find(ZooModule::kId));
        ASSERT_NE(module, nullptr);
        module->setCareSettings({ .enabled = false });
        const auto* scenario = FindScriptedScenario("m1-capybara");
        ASSERT_NE(scenario, nullptr);
        auto options = scenario->defaults;
        options.keepers = 0;
        seed();
        const auto built = scenario->build(gameState(), *context, options);
        ASSERT_TRUE(built.success) << built.error;
        tick(1);
        for (auto* animal : Animals())
            animal->condition = AnimalCondition::none;
    }

    Staff* hireVet()
    {
        GameActions::StaffHireNewAction action(true, StaffType::vet, kObjectEntryIndexNull, 0);
        gInUpdateCode = true;
        const auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        EXPECT_EQ(result.error, GameActions::Status::ok) << result.getErrorMessage();
        if (result.error != GameActions::Status::ok)
            return nullptr;
        return gameState().entities.getEntity<Staff>(result.getData<GameActions::StaffHireNewActionResult>().StaffEntityId);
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

    static bool InPen(const TileCoordsXY& tile)
    {
        return tile.x >= 11 && tile.x <= 15 && tile.y >= 14 && tile.y <= 18;
    }

    static bool Treating(const Staff& vet)
    {
        return vet.state == PeepState::tendingEnclosure && PenVisit::KindOf(vet) == PenVisit::TaskKind::treat;
    }
};

TEST_F(ZooVet, HireCreatesVetRow)
{
    ASSERT_NO_FATAL_FAILURE(build());
    const auto* row = FindStaffTypeDescriptor(StaffType::vet);
    ASSERT_NE(row, nullptr);
    EXPECT_EQ(row->scriptName, "vet");
    EXPECT_EQ(row->animationPeepType, AnimationPeepType::vet);
    EXPECT_EQ(getAnimationPeepType(StaffType::vet), AnimationPeepType::vet);
    EXPECT_NE(row->nameStringId, kStringIdNone);
    EXPECT_NE(row->hireStringId, kStringIdNone);

    auto* vet = hireVet();
    ASSERT_NE(vet, nullptr);
    EXPECT_EQ(vet->assignedStaffType, StaffType::vet);
    EXPECT_EQ(vet->animationObjectIndex, context->GetObjectManager().GetLoadedObjectEntryIndex(kVetAnimationsObjectId));
    EXPECT_EQ(GetStaffWage(StaffType::vet), kVetWage);
    EXPECT_EQ(vet->tShirtColour, kVetColour);
    Formatter ft;
    vet->formatNameTo(ft);
    EXPECT_NE(ft.Data(), nullptr);
}

// The coat and cap are a primary mask (D-2113), drawn in the staff colour: light blue for a vet unless the park
// changes it, as for the keeper (D-2005).
TEST_F(ZooVet, HiredVetWearsStaffColour)
{
    ASSERT_NO_FATAL_FAILURE(build());
    auto* vet = hireVet();
    ASSERT_NE(vet, nullptr);
    EXPECT_EQ(StaffGetColour(StaffType::vet), kVetColour);
    EXPECT_EQ(vet->tShirtColour, StaffGetColour(StaffType::vet));
    EXPECT_NE(StaffGetColour(StaffType::vet), StaffGetColour(StaffType::zookeeper)) << "told apart from the keeper";
}

TEST_F(ZooVet, TreatsIllAnimalThroughGate)
{
    ASSERT_NO_FATAL_FAILURE(build());
    auto* vet = hireVet();
    ASSERT_NE(vet, nullptr);
    auto* patient = Animals().front();
    const auto patientId = patient->id;
    patient->condition = AnimalCondition::ill;
    patient->conditionDays = 1;

    StaffMotionTrace trace(*vet, InPen, kGateInside, kGatePath);
    auto animalBefore = patient->getLocation();
    std::vector<std::string> animalViolations;
    bool sawTreatment = false;
    bool heldWhileTreated = true;
    bool cameOut = false;
    for (uint32_t t = 0; t < kVisitTicks && !cameOut; t++)
    {
        tickWithoutDung(1);
        trace.observe(t);
        patient = gameState().entities.getEntity<Animal>(patientId);
        ASSERT_NE(patient, nullptr);
        const auto now = patient->getLocation();
        if (std::abs(now.x - animalBefore.x) + std::abs(now.y - animalBefore.y) > StaffMotionTrace::kMaxStepPerTick)
            animalViolations.push_back("animal jumped at tick " + std::to_string(t));
        if (patient->state == AnimalState::beingTreated)
        {
            sawTreatment = true;
            heldWhileTreated = heldWhileTreated && now == animalBefore;
            EXPECT_EQ(patient->carerId, vet->id);
        }
        animalBefore = now;
        cameOut = trace.wentIn() && !trace.inPen() && vet->state != PeepState::tendingEnclosure;
    }

    EXPECT_TRUE(trace.violations().empty()) << trace.firstViolation();
    EXPECT_TRUE(animalViolations.empty()) << animalViolations.front();
    EXPECT_TRUE(sawTreatment);
    EXPECT_TRUE(heldWhileTreated) << "the animal holds still while it is treated";
    EXPECT_TRUE(cameOut);
    EXPECT_EQ(patient->condition, AnimalCondition::none);
    EXPECT_TRUE(patient->carerId.IsNull());
    EXPECT_NE(patient->state, AnimalState::beingTreated);
    EXPECT_EQ(zoo().careTotals.treatments, 1u);
}

// Animal moves (D-3480, D-3484): an ill animal in a player's hand is nobody's patient until it is put back.
TEST_F(ZooVet, ASickAnimalInThePlayersHandIsNotVisited)
{
    ASSERT_NO_FATAL_FAILURE(build());
    auto* vet = hireVet();
    ASSERT_NE(vet, nullptr);
    auto* patient = Animals().front();
    patient->condition = AnimalCondition::ill;
    patient->conditionDays = 1;
    const auto lift = [&](AnimalMoveStep step) {
        const AnimalMoveAction action(step, patient->id);
        gInUpdateCode = true;
        const auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        return result.error;
    };
    ASSERT_EQ(lift(AnimalMoveStep::pickUp), GameActions::Status::ok);

    constexpr uint32_t kHeldTicks = 1500;
    for (uint32_t t = 0; t < kHeldTicks; t++)
    {
        tickWithoutDung(1);
        ASSERT_TRUE(patient->carerId.IsNull()) << "claimed while held, tick " << t;
    }
    EXPECT_EQ(zoo().careTotals.treatments, 0u);

    ASSERT_EQ(lift(AnimalMoveStep::cancel), GameActions::Status::ok);
    for (uint32_t t = 0; t < kVisitTicks && zoo().careTotals.treatments == 0; t++)
        tickWithoutDung(1);
    EXPECT_EQ(zoo().careTotals.treatments, 1u) << "put back, it is treated as before";
}

TEST_F(ZooVet, OneCarerPerAnimal)
{
    ASSERT_NO_FATAL_FAILURE(build());
    auto* first = hireVet();
    auto* second = hireVet();
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    auto* patient = Animals().front();
    patient->condition = AnimalCondition::injured;

    uint32_t mostTreating = 0;
    for (uint32_t t = 0; t < kVisitTicks && zoo().careTotals.treatments == 0; t++)
    {
        tickWithoutDung(1);
        mostTreating = std::max<uint32_t>(mostTreating, (Treating(*first) ? 1 : 0) + (Treating(*second) ? 1 : 0));
    }

    EXPECT_EQ(zoo().careTotals.treatments, 1u);
    EXPECT_EQ(mostTreating, 1u) << "only the vet holding the claim goes in";
}

TEST_F(ZooVet, TargetDiesMidVisitVetLeaves)
{
    ASSERT_NO_FATAL_FAILURE(build());
    auto* vet = hireVet();
    ASSERT_NE(vet, nullptr);
    auto* patient = Animals().front();
    const auto patientId = patient->id;
    patient->condition = AnimalCondition::ill;

    StaffMotionTrace trace(*vet, InPen, kGateInside, kGatePath);
    uint32_t t = 0;
    for (; t < kVisitTicks; t++)
    {
        tickWithoutDung(1);
        trace.observe(t);
        const TileCoordsXY here{ CoordsXY{ vet->x, vet->y } };
        if (Treating(*vet) && InPen(here) && here != kGateInside)
            break;
    }
    ASSERT_TRUE(Treating(*vet)) << "the vet went in";
    gameState().entities.getEntity<Animal>(patientId)->remove(gameState());

    bool cameOut = false;
    for (; t < kVisitTicks && !cameOut; t++)
    {
        tickWithoutDung(1);
        trace.observe(t);
        cameOut = !trace.inPen() && vet->state != PeepState::tendingEnclosure;
    }
    EXPECT_TRUE(cameOut);
    EXPECT_TRUE(trace.violations().empty()) << trace.firstViolation();
    EXPECT_EQ(zoo().careTotals.treatments, 0u);
}

// C1 (M11 step 10): a save taken while the vet treats its patient plays on exactly as the unbroken game, through
// the treatment and the walk out.
TEST_F(ZooVet, ReloadMidTreatmentMatchesUnbroken)
{
    constexpr uint32_t kTicksAfterSave = 600;
    ASSERT_NO_FATAL_FAILURE(build());
    ASSERT_NE(hireVet(), nullptr);
    auto* patient = Animals().front();
    const auto patientId = patient->id;
    patient->condition = AnimalCondition::ill;
    uint32_t t = 0;
    for (; t < kVisitTicks; t++)
    {
        tickWithoutDung(1);
        if (gameState().entities.getEntity<Animal>(patientId)->state == AnimalState::beingTreated)
            break;
    }
    ASSERT_LT(t, kVisitTicks) << "the vet is treating its patient";
    ExpectReloadMatchesUnbroken(*context, kTicksAfterSave);
    EXPECT_EQ(zoo().careTotals.treatments, 1u) << "the treatment finished within the checked ticks";
}

// A vet the player drops inside a pen is off the path with no visit to walk out of: like the keeper (D-3520), it
// has to walk out by the gate instead of wandering the fence for good (D-3524), crossing the fence nowhere else.
TEST_F(ZooVet, WalksOutThroughTheGateWhenDroppedInsideAPen)
{
    constexpr uint32_t kMaxTicksToGetOut = 1500;
    ASSERT_NO_FATAL_FAILURE(build());
    auto* vet = hireVet();
    ASSERT_NE(vet, nullptr);
    tick(60);
    for (const TileCoordsXY drop : { TileCoordsXY{ 11, 14 }, TileCoordsXY{ 15, 18 } })
    {
        SCOPED_TRACE("dropped at " + std::to_string(drop.x) + "," + std::to_string(drop.y));
        vet->pickup();
        const auto at = TileCoordsXYZ{ CoordsXYZ{ drop.toCoordsXY(), TileElementHeight(drop.toCoordsXY()) } };
        ASSERT_EQ(vet->place(at, true).error, GameActions::Status::ok);

        auto previous = vet->getLocation();
        bool gotOut = false;
        std::string violation;
        for (uint32_t t = 0; t < kMaxTicksToGetOut && !gotOut; t++)
        {
            tickWithoutDung(1);
            const auto now = vet->getLocation();
            const TileCoordsXY before{ CoordsXY{ previous } };
            const TileCoordsXY here{ CoordsXY{ now } };
            const bool atGate = (before == kGateInside && here == kGatePath) || (before == kGatePath && here == kGateInside);
            if (InPen(before) != InPen(here) && !atGate && violation.empty())
                violation = "crossed the fence away from the gate at tick " + std::to_string(t);
            gotOut = !InPen(here) && vet->state != PeepState::tendingEnclosure && !vet->getNextIsSurface();
            previous = now;
        }
        EXPECT_TRUE(gotOut) << "still inside the fence after " << kMaxTicksToGetOut << " ticks";
        EXPECT_TRUE(violation.empty()) << violation;
    }
}
