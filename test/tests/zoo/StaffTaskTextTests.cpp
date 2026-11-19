/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M13 step 4 (D-2305): the staff list and the staff window word a zookeeper's and a vet's tasks instead of "Walking".
// The text is read from the committed state through the same formatter both windows call.

#include "ZooTestFixture.h"

#include <cstring>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/peep/PeepActionFormat.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <openrct2/zoo/staff/StaffTaskText.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooStaffTaskText : public ZooTestFixture
{
protected:
    // The m1 pen with its one keeper.
    Staff* keeper()
    {
        const auto* scenario = FindScriptedScenario("m1-capybara");
        EXPECT_NE(scenario, nullptr);
        if (scenario == nullptr)
            return nullptr;
        auto options = scenario->defaults;
        options.keepers = 1;
        seed();
        const auto built = scenario->build(gameState(), *context, options);
        EXPECT_TRUE(built.success) << built.error;
        tick(1);
        for (auto* staff : EntityList<Staff>())
            return staff;
        return nullptr;
    }

    // The first thing the staff window's action line formats: the string id of the action's text.
    static StringId ActionText(const Staff& staff)
    {
        Formatter ft;
        formatPeepActionTo(staff, ft);
        StringId id{};
        std::memcpy(&id, ft.Data(), sizeof(id));
        return id;
    }
};

TEST_F(ZooStaffTaskText, IdleKeeperStillWalking)
{
    auto* staff = keeper();
    ASSERT_NE(staff, nullptr);
    staff->setState(PeepState::patrolling);

    EXPECT_FALSE(StaffTaskText(*staff).has_value());
    EXPECT_EQ(ActionText(*staff), STR_WALKING);
}

TEST_F(ZooStaffTaskText, FeedingKeeperShowsFeeding)
{
    auto* staff = keeper();
    ASSERT_NE(staff, nullptr);
    staff->setState(PeepState::feedingAnimals);

    EXPECT_EQ(ActionText(*staff), STR_ZOO_STAFF_TASK_FEEDING);
}

TEST_F(ZooStaffTaskText, HostingKeeperShowsHosting)
{
    auto* staff = keeper();
    ASSERT_NE(staff, nullptr);
    staff->setState(PeepState::hostingEncounter);

    EXPECT_EQ(ActionText(*staff), STR_ZOO_STAFF_TASK_HOSTING);
}

TEST_F(ZooStaffTaskText, EachPenTaskShowsItsName)
{
    auto* staff = keeper();
    ASSERT_NE(staff, nullptr);
    struct Row
    {
        PenVisit::TaskKind kind;
        StringId text;
    };
    for (const auto& row : { Row{ PenVisit::TaskKind::clean, STR_ZOO_STAFF_TASK_CLEANING },
                             Row{ PenVisit::TaskKind::refill, STR_ZOO_STAFF_TASK_REFILLING },
                             Row{ PenVisit::TaskKind::recapture, STR_ZOO_STAFF_TASK_RECAPTURING } })
    {
        staff->setState(PeepState::patrolling);
        PenVisit::Begin(*staff, row.kind, PenVisit::Step::task5);
        EXPECT_EQ(ActionText(*staff), row.text) << static_cast<int>(row.kind);
    }
}

TEST_F(ZooStaffTaskText, VetTreatingShowsTreating)
{
    auto* staff = keeper();
    ASSERT_NE(staff, nullptr);
    staff->assignedStaffType = StaffType::vet;
    staff->setState(PeepState::patrolling);
    PenVisit::Begin(*staff, PenVisit::TaskKind::treat, PenVisit::Step::task5);

    EXPECT_EQ(ActionText(*staff), STR_ZOO_STAFF_TASK_TREATING);
}

TEST_F(ZooStaffTaskText, CoreStaffKeepTheirWording)
{
    auto* staff = keeper();
    ASSERT_NE(staff, nullptr);
    staff->assignedStaffType = StaffType::handyman;
    staff->setState(PeepState::mowing);

    EXPECT_EQ(ActionText(*staff), STR_MOWING_GRASS);
}
