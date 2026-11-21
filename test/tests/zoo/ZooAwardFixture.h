/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// The zoo awards' park (D-1709): two fenced pens of well-kept animals, with helpers to offer a month's award.

#include "ZooTestFixture.h"

#include <algorithm>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/management/Award.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/awards/ZooAwards.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string_view>

namespace OpenRCT2::ZooTest
{
    using namespace OpenRCT2::Zoo;

    constexpr std::string_view kCapybara = "zoo.animal.capybara";
    constexpr std::string_view kMeerkat = "zoo.animal.meerkat";

    // Offers the award each month for a year, with no award held when it starts, and says whether it was granted.
    // With k awards earned the rotation offers each within k months, so a year is enough for the ten the zoo has.
    inline bool GrantedWithinAYear(GameState_t& gameState, AwardType award)
    {
        gameState.park.flags.set(ParkFlag::parkOpen);
        for (uint32_t month = 0; month < 12; month++)
        {
            AwardReset();
            gameState.date.monthsElapsed = month;
            AwardUpdateAll();
            for (const auto& held : gameState.park.currentAwards)
            {
                if (held.type == award)
                    return true;
            }
        }
        return false;
    }

class ZooAwards : public ZooTestFixture
{
protected:
    // Two fenced pens: three capybaras in one, three meerkats in the other, all at welfare 200.
    void buildPark()
    {
        seed();
        ScriptedParkBuilder builder(gameState(), *context);
        const auto result = builder.map(16, 16)
                                .flatLand(14)
                                .ownAll()
                                .fenceRect({ 2, 2 }, { 6, 6 })
                                .fenceRect({ 9, 9 }, { 13, 13 })
                                .animal({ 3, 3 }, kCapybara)
                                .animal({ 4, 4 }, kCapybara)
                                .animal({ 5, 5 }, kCapybara)
                                .animal({ 10, 10 }, kMeerkat)
                                .animal({ 11, 11 }, kMeerkat)
                                .animal({ 12, 12 }, kMeerkat)
                                .openPark()
                                .finish();
        ASSERT_TRUE(result.success) << result.error;
        setWelfare(200);
        AwardReset();
        seed();
    }

    void setWelfare(uint8_t welfare)
    {
        for (auto* animal : EntityList<Animal>())
            animal->welfare = welfare;
    }

    void updateAt(uint32_t monthsElapsed)
    {
        gameState().date.monthsElapsed = monthsElapsed;
        AwardUpdateAll();
    }

    Animal* animalOf(std::string_view species)
    {
        const auto index = context->GetObjectManager().GetLoadedObjectEntryIndex(species);
        for (auto* animal : EntityList<Animal>())
        {
            if (animal->speciesIndex == index)
                return animal;
        }
        return nullptr;
    }

    bool hasAward(AwardType type)
    {
        const auto& awards = gameState().park.currentAwards;
        return std::any_of(awards.begin(), awards.end(), [type](const Award& award) { return award.type == type; });
    }

    ZooAwardFacts facts()
    {
        return CollectZooAwardFacts(gameState(), gameState().park);
    }
};
} // namespace OpenRCT2::ZooTest
