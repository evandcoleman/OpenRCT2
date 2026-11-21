/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The Animals tab of the rides-and-stalls list (D-3500..D-3503): the row model is a pure function of the game state and
// each stat sorts worst first. The window only draws these rows.

#include "ZooAnimalFixture.h"

#include <algorithm>
#include <openrct2/Context.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/presentation/AnimalList.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooAnimalList : public ZooAnimalFixture
{
protected:
    static constexpr uint16_t kLifespan = 1000;

    AnimalSpeciesLookup lookup()
    {
        return [this](ObjectEntryIndex index) { return context->GetObjectManager().GetLoadedObject<AnimalObject>(index); };
    }

    std::vector<AnimalListRow> rows()
    {
        return BuildAnimalList(GetZooState(gameState()).enclosures, lookup());
    }

    std::vector<AnimalListRow> sorted(AnimalListStat stat)
    {
        auto list = rows();
        SortAnimalList(list, stat);
        return list;
    }

    // A housed capybara with a lifecycle: `age` days old, a full-grown adult by default.
    Animal* animal(uint16_t age = 500, AnimalSex sex = AnimalSex::female)
    {
        buildOnce();
        auto* a = spawnAnimal({ 5, 5 }, pen_);
        if (a == nullptr)
            return nullptr;
        a->lifespanDays = kLifespan;
        a->ageDays = age;
        a->sex = sex;
        return a;
    }

    static std::vector<uint16_t> ids(const std::vector<AnimalListRow>& list)
    {
        std::vector<uint16_t> out;
        for (const auto& row : list)
            out.push_back(row.id.ToUnderlying());
        return out;
    }

    EnclosureId pen_{ EnclosureId::GetNull() };

private:
    void buildOnce()
    {
        if (!pen_.IsNull())
            return;
        buildPark();
        pen_ = encloseAround({ 5, 5 });
    }
};

TEST_F(ZooAnimalList, EmptyParkHasNoRows)
{
    buildPark();
    EXPECT_TRUE(rows().empty());
}

TEST_F(ZooAnimalList, OneRowPerAnimalWithItsSpeciesPenAndStats)
{
    auto* a = animal(500, AnimalSex::male);
    auto* b = animal();
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    a->welfare = 40;
    a->health = 90;
    a->fullness = 120;

    const auto list = rows();
    ASSERT_EQ(list.size(), 2u);
    EXPECT_EQ(list[0].id, a->id);
    EXPECT_EQ(list[1].id, b->id);
    EXPECT_EQ(list[0].species, capybara);
    EXPECT_EQ(list[0].pen, pen_);
    EXPECT_EQ(list[0].welfare, 40);
    EXPECT_EQ(list[0].health, 90);
    EXPECT_EQ(list[0].fullness, 120);
    EXPECT_TRUE(list[0].hasLifecycle);
    EXPECT_EQ(list[0].ageDays, 500);
    EXPECT_EQ(list[0].sex, AnimalSex::male);
}

TEST_F(ZooAnimalList, LooseAnimalHasNoPen)
{
    auto* a = animal();
    ASSERT_NE(a, nullptr);
    a->enclosure = EnclosureId::GetNull();
    a->homeTile = kUnknownHomeTile;
    a->state = AnimalState::unhoused;

    const auto list = rows();
    ASSERT_EQ(list.size(), 1u);
    EXPECT_TRUE(list[0].pen.IsNull());
}

TEST_F(ZooAnimalList, StatusIsPregnantJuvenileOrAdult)
{
    auto* adult = animal(500);
    auto* juvenile = animal(0);
    auto* expecting = animal(500);
    ASSERT_NE(expecting, nullptr);
    expecting->litter = 1;

    const auto list = rows();
    ASSERT_EQ(list.size(), 3u);
    EXPECT_EQ(list[0].status, AnimalListStatus::adult);
    EXPECT_EQ(list[1].status, AnimalListStatus::juvenile);
    EXPECT_EQ(list[2].status, AnimalListStatus::pregnant);
    (void)adult;
    (void)juvenile;
}

TEST_F(ZooAnimalList, ElderCountsAsAdult)
{
    auto* elder = animal(kLifespan - 1);
    ASSERT_NE(elder, nullptr);
    EXPECT_EQ(elder->lifeStage(lookup()(capybara)), LifeStage::elder);
    EXPECT_EQ(rows()[0].status, AnimalListStatus::adult);
}

TEST_F(ZooAnimalList, WelfareSortsLowestFirst)
{
    for (const uint8_t w : { 200, 10, 90 })
        animal()->welfare = w;
    const auto list = sorted(AnimalListStat::welfare);
    ASSERT_EQ(list.size(), 3u);
    EXPECT_EQ(list[0].welfare, 10);
    EXPECT_EQ(list[1].welfare, 90);
    EXPECT_EQ(list[2].welfare, 200);
}

TEST_F(ZooAnimalList, HealthSortsLowestFirst)
{
    for (const uint8_t h : { 255, 30, 120 })
        animal()->health = h;
    const auto list = sorted(AnimalListStat::health);
    EXPECT_EQ(list[0].health, 30);
    EXPECT_EQ(list[1].health, 120);
    EXPECT_EQ(list[2].health, 255);
}

TEST_F(ZooAnimalList, HungerSortsEmptiestFirst)
{
    for (const uint8_t f : { 100, 0, 250 })
        animal()->fullness = f;
    const auto list = sorted(AnimalListStat::hunger);
    EXPECT_EQ(list[0].fullness, 0);
    EXPECT_EQ(list[1].fullness, 100);
    EXPECT_EQ(list[2].fullness, 250);
}

TEST_F(ZooAnimalList, AgeSortsOldestFirst)
{
    for (const uint16_t age : { 100, 900, 400 })
        animal(age);
    const auto list = sorted(AnimalListStat::age);
    EXPECT_EQ(list[0].ageDays, 900);
    EXPECT_EQ(list[1].ageDays, 400);
    EXPECT_EQ(list[2].ageDays, 100);
}

TEST_F(ZooAnimalList, SexSortsFemalesFirst)
{
    animal(500, AnimalSex::male);
    animal(500, AnimalSex::female);
    animal(500, AnimalSex::male);
    const auto list = sorted(AnimalListStat::sex);
    EXPECT_EQ(list[0].sex, AnimalSex::female);
    EXPECT_EQ(list[1].sex, AnimalSex::male);
    EXPECT_EQ(list[2].sex, AnimalSex::male);
}

TEST_F(ZooAnimalList, StatusSortsPregnantThenJuvenileThenAdult)
{
    animal(500);
    animal(0);
    animal(500)->litter = 2;
    const auto list = sorted(AnimalListStat::status);
    EXPECT_EQ(list[0].status, AnimalListStatus::pregnant);
    EXPECT_EQ(list[1].status, AnimalListStatus::juvenile);
    EXPECT_EQ(list[2].status, AnimalListStatus::adult);
}

TEST_F(ZooAnimalList, AnimalsWithNoLifecycleSortLastByAgeAndSex)
{
    animal(100, AnimalSex::male);
    auto* ageless = animal(900);
    animal(300, AnimalSex::male);
    ASSERT_NE(ageless, nullptr);
    ageless->lifespanDays = 0; // no lifecycle: its age and sex mean nothing

    const auto byAge = sorted(AnimalListStat::age);
    EXPECT_EQ(byAge[0].ageDays, 300);
    EXPECT_EQ(byAge[1].ageDays, 100);
    EXPECT_EQ(byAge[2].id, ageless->id);

    const auto bySex = sorted(AnimalListStat::sex);
    EXPECT_EQ(bySex[2].id, ageless->id);
}

TEST_F(ZooAnimalList, TiesKeepEntityIdOrder)
{
    for (int i = 0; i < 4; i++)
        animal()->welfare = 77;
    const auto list = sorted(AnimalListStat::welfare);
    const auto order = ids(list);
    EXPECT_EQ(order.size(), 4u);
    EXPECT_TRUE(std::is_sorted(order.begin(), order.end()));
}

TEST_F(ZooAnimalList, BuildingTheListChangesNothing)
{
    animal()->welfare = 5;
    animal(0);
    EXPECT_EQ(rows(), rows());
}

TEST_F(ZooAnimalList, UnloadedSpeciesHasNoLifecycle)
{
    animal(0);
    const auto list = BuildAnimalList(GetZooState(gameState()).enclosures, [](ObjectEntryIndex) -> const AnimalObject* { return nullptr; });
    ASSERT_EQ(list.size(), 1u);
    EXPECT_FALSE(list[0].hasLifecycle);
    EXPECT_EQ(list[0].status, AnimalListStatus::adult);
}
