/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// What the animal window shows about an animal's life (M9), computed without any UI.

#include "ZooAnimalFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/care/Care.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/lifecycle/AnimalLifecycle.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/presentation/AnimalLifeSummary.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooAnimalLifeSummary : public ZooAnimalFixture
{
protected:
    const AnimalObject* species()
    {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara);
    }

    // A housed capybara set up as a young adult of `sex`, as placement makes it.
    Animal* youngAdult(AnimalSex sex)
    {
        const auto pen = encloseAround({ 5, 5 });
        auto* animal = spawnAnimal({ 5, 5 }, pen);
        if (animal != nullptr)
            GiveYoungAdultLifecycle(*animal, species()->getSpecies().lifecycle, sex);
        return animal;
    }
};

TEST_F(ZooAnimalLifeSummary, YoungAdultShowsSexStageAgeAndPrice)
{
    buildPark();
    auto* animal = youngAdult(AnimalSex::male);
    ASSERT_NE(animal, nullptr);
    animal->welfare = 180;

    const auto summary = SummariseAnimalLife(*animal, species(), true);

    EXPECT_TRUE(summary.hasLifecycle);
    EXPECT_EQ(summary.sex, AnimalSex::male);
    EXPECT_EQ(summary.stage, LifeStage::adult);
    EXPECT_EQ(summary.ageDays, species()->getSpecies().lifecycle->maturityDays);
    EXPECT_FALSE(summary.daysToBirth.has_value());
    EXPECT_EQ(summary.expectedYoung, 0);
    EXPECT_EQ(summary.saleValue, SaleValue(species()->getSpecies().price, LifeStage::adult, 180));
}

TEST_F(ZooAnimalLifeSummary, PregnancyShowsDaysToBirthAndLitter)
{
    buildPark();
    auto* animal = youngAdult(AnimalSex::female);
    ASSERT_NE(animal, nullptr);
    const auto gestation = species()->getSpecies().lifecycle->gestationDays;
    animal->litter = 2;
    animal->pregnancyDays = 10;

    auto summary = SummariseAnimalLife(*animal, species(), true);
    ASSERT_TRUE(summary.daysToBirth.has_value());
    EXPECT_EQ(*summary.daysToBirth, gestation - 10);
    EXPECT_EQ(summary.expectedYoung, 2);

    // Overdue (an escaped mother carries until she is home): due now, never negative.
    animal->pregnancyDays = gestation;
    summary = SummariseAnimalLife(*animal, species(), true);
    ASSERT_TRUE(summary.daysToBirth.has_value());
    EXPECT_EQ(*summary.daysToBirth, 0);
}

TEST_F(ZooAnimalLifeSummary, StageFollowsAgeAndSetsThePrice)
{
    buildPark();
    auto* animal = youngAdult(AnimalSex::female);
    ASSERT_NE(animal, nullptr);
    animal->welfare = 255;
    const auto& params = *species()->getSpecies().lifecycle;
    const auto price = species()->getSpecies().price;

    animal->ageDays = 3;
    auto summary = SummariseAnimalLife(*animal, species(), true);
    EXPECT_EQ(summary.stage, LifeStage::juvenile);
    EXPECT_EQ(summary.ageDays, 3);
    EXPECT_EQ(summary.saleValue, SaleValue(price, LifeStage::juvenile, 255));

    animal->ageDays = ElderAge(params, animal->lifespanDays);
    summary = SummariseAnimalLife(*animal, species(), true);
    EXPECT_EQ(summary.stage, LifeStage::elder);
    EXPECT_EQ(summary.saleValue, SaleValue(price, LifeStage::elder, 255));
}

TEST_F(ZooAnimalLifeSummary, NoMoneyParkSellsForNothing)
{
    buildPark();
    auto* animal = youngAdult(AnimalSex::female);
    ASSERT_NE(animal, nullptr);
    EXPECT_EQ(SummariseAnimalLife(*animal, species(), false).saleValue, 0);
}

// An animal whose lifecycle was never set (or a species without the block) shows no life line: an adult with no
// sex or age to report. An unloaded species also sells for nothing.
TEST_F(ZooAnimalLifeSummary, WithoutALifecycleShowsNoLife)
{
    buildPark();
    const auto pen = encloseAround({ 5, 5 });
    auto* animal = spawnAnimal({ 5, 5 }, pen);
    ASSERT_NE(animal, nullptr);
    ASSERT_EQ(animal->lifespanDays, 0);

    auto summary = SummariseAnimalLife(*animal, species(), true);
    EXPECT_FALSE(summary.hasLifecycle);
    EXPECT_EQ(summary.stage, LifeStage::adult);
    EXPECT_GT(summary.saleValue, 0);

    summary = SummariseAnimalLife(*animal, nullptr, true);
    EXPECT_FALSE(summary.hasLifecycle);
    EXPECT_EQ(summary.saleValue, 0);
}

// M11 (D-2115): the condition line reads "Ill, day 3" / "Injured" / "Being treated", the escape line
// "Escaped, day 2 of 10" / "Sedated" / "Being led home". Days count from 1 on the first day.
TEST_F(ZooAnimalLifeSummary, ConditionAndEscape)
{
    buildPark();
    auto* animal = youngAdult(AnimalSex::female);
    ASSERT_NE(animal, nullptr);

    auto summary = SummariseAnimalLife(*animal, species(), true);
    EXPECT_EQ(summary.care, CareStatus::healthy);
    EXPECT_EQ(summary.escape, EscapeStatus::housed);

    animal->condition = AnimalCondition::ill;
    animal->conditionDays = 2;
    summary = SummariseAnimalLife(*animal, species(), true);
    EXPECT_EQ(summary.care, CareStatus::ill);
    EXPECT_EQ(summary.conditionDay, 3);

    animal->condition = AnimalCondition::injured;
    EXPECT_EQ(SummariseAnimalLife(*animal, species(), true).care, CareStatus::injured);

    animal->holdForTreatment(0);
    EXPECT_EQ(SummariseAnimalLife(*animal, species(), true).care, CareStatus::beingTreated);
    animal->releaseFromCarer();

    animal->condition = AnimalCondition::none;
    animal->state = AnimalState::unhoused;
    animal->escapedDays = 1;
    summary = SummariseAnimalLife(*animal, species(), true);
    EXPECT_EQ(summary.care, CareStatus::healthy);
    EXPECT_EQ(summary.escape, EscapeStatus::escaped);
    EXPECT_EQ(summary.escapeDay, 2);
    EXPECT_EQ(summary.escapeDeadlineDays, kEscapeDeadlineDays);

    animal->sedate();
    EXPECT_EQ(SummariseAnimalLife(*animal, species(), true).escape, EscapeStatus::sedated);
    animal->startLed();
    EXPECT_EQ(SummariseAnimalLife(*animal, species(), true).escape, EscapeStatus::ledHome);
}
