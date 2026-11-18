/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M17 (part D, D-2712): zoo parks carry the entertainer costumes, so the staff window's entertainer tab has someone
// to hire; a park without any costume refuses the hire with a message that says why.

#include "ZooTestFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/peep/PeepAnimations.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

#include <variant>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    // RCT2's entertainer costumes (Legacy.cpp's costume table).
    constexpr size_t kCostumeCount = 11;
} // namespace

class ZooEntertainers : public ZooTestFixture
{
protected:
    void build()
    {
        auto result = Zoo::ScriptedParkBuilder(gameState(), *context)
                          .map(16, 16)
                          .flatLand(14)
                          .ownAll()
                          .pathLine({ 3, 3 }, { 8, 3 })
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    GameActions::Result hire(ObjectEntryIndex costume)
    {
        GameActions::StaffHireNewAction action(true, StaffType::entertainer, costume, 0);
        gInUpdateCode = true;
        auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        return result;
    }
};

TEST_F(ZooEntertainers, ZooParksCarryTheCostumes)
{
    build();
    const auto costumes = findAllPeepAnimationsIndexesForType(AnimationPeepType::entertainer);
    EXPECT_EQ(costumes.size(), kCostumeCount);
    ASSERT_FALSE(costumes.empty());
    const auto result = hire(costumes.front());
    EXPECT_EQ(result.error, GameActions::Status::ok) << result.getErrorMessage();
}

TEST_F(ZooEntertainers, HiringWithNoCostumeSaysWhy)
{
    build();
    std::vector<ObjectEntryDescriptor> loaded;
    auto& objects = context->GetObjectManager();
    for (const auto index : findAllPeepAnimationsIndexesForType(AnimationPeepType::entertainer))
        loaded.push_back(objects.GetLoadedObject(ObjectType::peepAnimations, index)->GetDescriptor());
    objects.UnloadObjects(loaded);
    ASSERT_TRUE(findAllPeepAnimationsIndexesForType(AnimationPeepType::entertainer).empty());

    const auto result = hire(kObjectEntryIndexNull);
    EXPECT_EQ(result.error, GameActions::Status::invalidParameters);
    ASSERT_TRUE(std::holds_alternative<StringId>(result.errorMessage));
    EXPECT_EQ(std::get<StringId>(result.errorMessage), STR_ZOO_NO_ENTERTAINER_COSTUMES) << result.getErrorMessage();
}
