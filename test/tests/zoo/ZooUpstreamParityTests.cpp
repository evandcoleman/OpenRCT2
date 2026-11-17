/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Upstream parity (D-1412 risk 1, D-1702): a park without zoo content behaves exactly as it does with
// no park-sim modules at all, under every core seam the zoo plugs into.

#include "../TestData.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/Date.h>
#include <openrct2/GameState.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/management/Award.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/scenario/ScenarioObjective.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooState.h>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    struct UpstreamOutcome
    {
        int32_t rating{};
        uint32_t suggestedGuestMaximum{};
        uint16_t parkRating{};
        std::string entities;

        bool operator==(const UpstreamOutcome&) const = default;
    };

    // The awards and RNG state after one AwardUpdateAll.
    struct AwardStep
    {
        std::vector<std::pair<uint16_t, uint16_t>> awards; // type, months left
        uint32_t rngS0{};
        uint32_t rngS1{};

        bool operator==(const AwardStep&) const = default;
    };

    constexpr int32_t kAwardMonths = 24;

    // Objective statuses for every upstream type, before, at and after its deadline.
    using ObjectiveStatuses = std::vector<Scenario::ObjectiveStatus>;
    constexpr uint8_t kObjectiveYear = 1;
} // namespace

class ZooUpstreamParity : public ZooTestFixture
{
protected:
    // Replaces the context with one that has no park-sim modules: real upstream behaviour.
    void useNoModules()
    {
        context.reset();
        context = CreateContext(
            CreatePlatformEnvironment(), Audio::CreateDummyAudioContext(), Ui::CreateDummyUiContext(),
            std::make_unique<Sim::SimModuleRegistry>());
        ASSERT_TRUE(context->Initialise());
        ASSERT_EQ(context->GetSimModules().size(), 0u);
    }

    // nullopt when the fixture can't load (TestData paths are relative: run from build/).
    bool loadEverythingPark()
    {
        return context->LoadParkFromFile(TestData::GetParkPath("EverythingPark.park"));
    }

    // An upstream park with rides and guests, run for a while: what the rating code sees.
    std::optional<UpstreamOutcome> runEverythingPark()
    {
        if (!loadEverythingPark())
            return std::nullopt;
        seed();
        tick(2048);
        auto& park = gameState().park;
        return UpstreamOutcome{ Park::CalculateParkRating(park, gameState()), park.suggestedGuestMaximum, park.rating,
                                gameState().entities.getAllEntitiesChecksum().toString() };
    }

    // Two years of monthly award updates on the open park, recorded after every call.
    std::optional<std::vector<AwardStep>> runAwards()
    {
        if (!loadEverythingPark())
            return std::nullopt;
        seed();
        gameState().park.flags.set(ParkFlag::parkOpen);
        std::vector<AwardStep> steps;
        for (int32_t month = 0; month < kAwardMonths; month++)
        {
            gameState().date.monthsElapsed++;
            AwardUpdateAll();
            AwardStep step;
            for (const auto& award : gameState().park.currentAwards)
                step.awards.emplace_back(EnumValue(award.type), award.time);
            step.rngS0 = ScenarioRandState().s0;
            step.rngS1 = ScenarioRandState().s1;
            steps.push_back(std::move(step));
        }
        return steps;
    }
};

// Every upstream objective type on a fixed state, around its deadline.
static std::optional<ObjectiveStatuses> CheckUpstreamObjectives(GameState_t& gameState)
{
    ObjectiveStatuses statuses;
    for (auto type = 0; type < EnumValue(Scenario::ObjectiveType::module); type++)
    {
        for (uint32_t months : { 0u, uint32_t{ MONTH_COUNT * kObjectiveYear }, uint32_t{ MONTH_COUNT * kObjectiveYear + 1 } })
        {
            Scenario::Objective objective{};
            objective.Type = static_cast<Scenario::ObjectiveType>(type);
            objective.Year = kObjectiveYear;
            objective.NumGuests = 1;
            objective.Currency = 1;
            gameState.scenarioCompletedCompanyValue = kMoney64Undefined;
            gameState.date = Date{ months, 0 };
            statuses.push_back(objective.Check(gameState.park, gameState));
        }
    }
    return statuses;
}

// A park without zoo content must rate, size and simulate exactly as upstream (no modules at all).
TEST_F(ZooUpstreamParity, ParkWithoutZooStateMatchesUpstream)
{
    const auto withZooModule = runEverythingPark();
    ASSERT_TRUE(withZooModule.has_value()) << "could not load EverythingPark.park";
    EXPECT_TRUE(GetZooState(gameState()).enclosures.all().empty());
    EXPECT_GT(withZooModule->suggestedGuestMaximum, 0u);

    useNoModules();
    const auto upstream = runEverythingPark();
    ASSERT_TRUE(upstream.has_value()) << "could not load EverythingPark.park";

    EXPECT_EQ(*withZooModule, *upstream);
}

// D-1708: module awards are offered after upstream's random pick and never draw random numbers, so a
// park without zoo content gets exactly upstream's awards, in the same order, with the same RNG.
TEST_F(ZooUpstreamParity, AwardsUnchanged)
{
    const auto withZooModule = runAwards();
    ASSERT_TRUE(withZooModule.has_value()) << "could not load EverythingPark.park";

    useNoModules();
    const auto upstream = runAwards();
    ASSERT_TRUE(upstream.has_value()) << "could not load EverythingPark.park";

    bool anyAward = false;
    for (const auto& step : *upstream)
        anyAward |= !step.awards.empty();
    EXPECT_TRUE(anyAward) << "the fixture should earn upstream awards, or the comparison proves little";
    ASSERT_EQ(withZooModule->size(), upstream->size());
    for (size_t i = 0; i < upstream->size(); i++)
        EXPECT_EQ((*withZooModule)[i], (*upstream)[i]) << "month " << i;
}

// D-1706: the module objective type is new; every upstream type is checked exactly as before.
TEST_F(ZooUpstreamParity, ObjectivesUnchanged)
{
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    const auto withZooModule = CheckUpstreamObjectives(gameState());

    useNoModules();
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    const auto upstream = CheckUpstreamObjectives(gameState());

    ASSERT_TRUE(withZooModule.has_value() && upstream.has_value());
    EXPECT_EQ(*withZooModule, *upstream);
    EXPECT_NE(std::count(upstream->begin(), upstream->end(), Scenario::ObjectiveStatus::success), 0)
        << "some objectives should be met on the fixture, or the comparison proves little";
}
