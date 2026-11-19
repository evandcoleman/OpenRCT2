/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M9 trade (D-1908): selling an animal refunds a share of its price by stage and welfare; buying and selling both
// book to ExpenditureType::animalTrade.

#include "../TestData.h"
#include "ZooAnimalFixture.h"

#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/management/Finance.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/actions/AnimalSellAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooTrade : public ZooAnimalFixture
{
protected:
    GameActions::Result run(const GameActions::GameAction& action)
    {
        gInUpdateCode = true;
        auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        return result;
    }

    Animal* place(const TileCoordsXY& tile)
    {
        auto result = run(AnimalPlaceAction(tile.toCoordsXY(), capybara));
        EXPECT_EQ(result.error, GameActions::Status::ok);
        if (result.error != GameActions::Status::ok)
            return nullptr;
        return gameState().entities.getEntity<Animal>(result.getData<AnimalPlaceActionResult>().animalId);
    }

    const AnimalObject& species()
    {
        return *context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara);
    }

    money64 tradeColumn()
    {
        return gameState().park.expenditureTable[0][EnumValue(ExpenditureType::animalTrade)];
    }

    // Sells `animal` and returns how much cash it brought in.
    money64 sell(const Animal& animal)
    {
        const auto before = gameState().park.cash;
        EXPECT_EQ(run(AnimalSellAction(animal.id)).error, GameActions::Status::ok);
        return gameState().park.cash - before;
    }
};

TEST_F(ZooTrade, SellRefundsStageValue)
{
    buildPark();
    const auto price = species().getSpecies().price;
    const auto& params = *species().getSpecies().lifecycle;

    auto* adult = place({ 5, 5 });
    ASSERT_NE(adult, nullptr);
    adult->welfare = 200;
    ASSERT_EQ(adult->lifeStage(&species()), LifeStage::adult);
    // Query shows the refund as a negative cost without changing anything.
    const auto query = GameActions::Query(std::make_unique<AnimalSellAction>(adult->id).get(), gameState());
    ASSERT_EQ(query.error, GameActions::Status::ok);
    EXPECT_EQ(query.cost, -SaleValue(price, LifeStage::adult, 200));
    EXPECT_EQ(sell(*adult), SaleValue(price, LifeStage::adult, 200));

    auto* juvenile = place({ 5, 6 });
    ASSERT_NE(juvenile, nullptr);
    juvenile->ageDays = 0;
    juvenile->welfare = 255;
    EXPECT_EQ(sell(*juvenile), SaleValue(price, LifeStage::juvenile, 255));

    auto* elder = place({ 6, 5 });
    ASSERT_NE(elder, nullptr);
    elder->ageDays = ElderAge(params, elder->lifespanDays);
    elder->welfare = 0;
    EXPECT_EQ(sell(*elder), SaleValue(price, LifeStage::elder, 0));

    EXPECT_EQ(GetZooState(gameState()).lifecycleTotals.sales, 3u);
    // Not vacuous: the three stages are worth different amounts (adults most, D-1908).
    EXPECT_GT(SaleValue(price, LifeStage::adult, 200), SaleValue(price, LifeStage::juvenile, 255));
    EXPECT_GT(SaleValue(price, LifeStage::juvenile, 255), SaleValue(price, LifeStage::elder, 0));
    EXPECT_GT(SaleValue(price, LifeStage::elder, 0), 0);

    // An unknown animal is refused.
    EXPECT_EQ(run(AnimalSellAction(adult->id)).error, GameActions::Status::invalidParameters);
}

TEST_F(ZooTrade, NoMoneyParkSellsForNothing)
{
    buildPark();
    auto* animal = place({ 5, 5 });
    ASSERT_NE(animal, nullptr);
    gameState().park.flags.set(ParkFlag::noMoney);
    const auto column = tradeColumn();
    EXPECT_EQ(sell(*animal), 0);
    EXPECT_EQ(tradeColumn(), column);
    EXPECT_EQ(gameState().entities.getEntityListCount(EntityType::animal), 0u);
}

TEST_F(ZooTrade, PurchaseAndSaleUseAnimalTrade)
{
    buildPark();
    const auto price = species().getSpecies().price;
    const auto landscaping = gameState().park.expenditureTable[0][EnumValue(ExpenditureType::landscaping)];
    EXPECT_EQ(tradeColumn(), 0);

    auto* animal = place({ 5, 5 });
    ASSERT_NE(animal, nullptr);
    EXPECT_EQ(tradeColumn(), -price);
    animal->welfare = 255;
    const auto refund = sell(*animal);
    EXPECT_GT(refund, 0);
    EXPECT_EQ(tradeColumn(), -price + refund);
    EXPECT_EQ(gameState().park.expenditureTable[0][EnumValue(ExpenditureType::landscaping)], landscaping);
}

TEST_F(ZooTrade, SellEmptiesPenAndDissolves)
{
    buildPark();
    auto* animal = place({ 5, 5 });
    ASSERT_NE(animal, nullptr);
    tick(1);
    ASSERT_EQ(GetZooState(gameState()).enclosures.all().size(), 1u);

    sell(*animal);
    tick(1);

    EXPECT_EQ(gameState().entities.getEntityListCount(EntityType::animal), 0u);
    EXPECT_TRUE(GetZooState(gameState()).enclosures.all().empty());
}

// A save from before the animal trade column loads it as zero (loading resets the finance history before
// ParkFile reads the columns it has, as D-1507 pins for donations).
TEST_F(ZooTrade, OldSaveFinanceColumnReadsZero)
{
    buildPark();
    for (auto& month : gameState().park.expenditureTable)
        month[EnumValue(ExpenditureType::animalTrade)] = 1234;

    ASSERT_TRUE(context->LoadParkFromFile(TestData::GetParkPath("EverythingPark.park")));

    for (const auto& month : gameState().park.expenditureTable)
        EXPECT_EQ(month[EnumValue(ExpenditureType::animalTrade)], 0);
}

// M23 (D-3316): a park saved before the encounters row has fewer columns; the new one reads zero and nothing shifts.
TEST_F(ZooTrade, OldSaveEncounterColumnReadsZero)
{
    buildPark();
    for (auto& month : gameState().park.expenditureTable)
        month[EnumValue(ExpenditureType::animalEncounters)] = 4321;

    ASSERT_TRUE(context->LoadParkFromFile(TestData::GetParkPath("EverythingPark.park")));

    for (const auto& month : gameState().park.expenditureTable)
        EXPECT_EQ(month[EnumValue(ExpenditureType::animalEncounters)], 0);
}
