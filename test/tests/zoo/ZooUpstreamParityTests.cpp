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
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/actions/ride/RideCreateAction.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/management/Award.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectLimits.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/scenario/ScenarioObjective.h>
#include <openrct2/sim/RideGate.h>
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

    // Research after a long stretch at maximum funding: both lists, progress and the RNG.
    struct ResearchOutcome
    {
        std::vector<std::pair<uint32_t, uint8_t>> invented; // raw value, category
        std::vector<std::pair<uint32_t, uint8_t>> uninvented;
        uint8_t stage{};
        uint16_t progress{};
        uint32_t rngS0{};
        uint32_t rngS1{};

        bool operator==(const ResearchOutcome&) const = default;
    };
    constexpr int32_t kResearchSteps = 20000;
    // Past a day boundary so daily finance updates run too.
    constexpr uint32_t kFinanceTicks = 2048;

    std::vector<std::pair<uint32_t, uint8_t>> ResearchList(const std::vector<ResearchItem>& items)
    {
        std::vector<std::pair<uint32_t, uint8_t>> out;
        for (const auto& item : items)
            out.emplace_back(item.rawValue, EnumValue(item.category));
        return out;
    }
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

    // Finances after the park has run a while with money: every column of every month, cash and today's spending.
    struct FinanceOutcome
    {
        std::vector<money64> table;
        money64 cash{};
        money64 currentExpenditure{};
        money64 currentProfit{};

        bool operator==(const FinanceOutcome&) const = default;
    };

    std::optional<FinanceOutcome> runFinances()
    {
        if (!loadEverythingPark())
            return std::nullopt;
        seed();
        gameState().park.flags.unset(ParkFlag::noMoney);
        gameState().park.flags.set(ParkFlag::parkOpen);
        tick(kFinanceTicks);
        FinanceOutcome outcome;
        const auto& park = gameState().park;
        for (const auto& month : park.expenditureTable)
            outcome.table.insert(outcome.table.end(), std::begin(month), std::end(month));
        outcome.cash = park.cash;
        outcome.currentExpenditure = park.currentExpenditure;
        outcome.currentProfit = park.currentProfit;
        return outcome;
    }

    // ResearchFix (as a load runs it), then research at maximum funding for kResearchSteps updates.
    std::optional<ResearchOutcome> runResearch()
    {
        if (!loadEverythingPark())
            return std::nullopt;
        seed();
        ResearchFix();
        auto& gs = gameState();
        gs.researchFundingLevel = RESEARCH_FUNDING_MAXIMUM;
        for (int32_t i = 1; i <= kResearchSteps; i++)
        {
            gs.currentTicks = static_cast<uint32_t>(i) * 32;
            ResearchUpdate();
        }
        return ResearchOutcome{ ResearchList(gs.researchItemsInvented), ResearchList(gs.researchItemsUninvented),
                                gs.researchProgressStage, gs.researchProgress, ScenarioRandState().s0,
                                ScenarioRandState().s1 };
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

// D-1704: module research items are a new entry type; upstream research runs exactly as before.
TEST_F(ZooUpstreamParity, ResearchUnchanged)
{
    const auto withZooModule = runResearch();
    ASSERT_TRUE(withZooModule.has_value()) << "could not load EverythingPark.park";

    useNoModules();
    const auto upstream = runResearch();
    ASSERT_TRUE(upstream.has_value()) << "could not load EverythingPark.park";

    EXPECT_FALSE(upstream->invented.empty());
    EXPECT_EQ(*withZooModule, *upstream);
}

// D-1908 (and D-1507's columns before it): the zoo's finance columns are appended after upstream's and stay at zero
// in a park without zoo content, so every upstream figure is the same with or without the zoo module.
TEST_F(ZooUpstreamParity, FinanceUnchangedWithoutModule)
{
    const auto withZooModule = runFinances();
    ASSERT_TRUE(withZooModule.has_value()) << "could not load EverythingPark.park";

    useNoModules();
    const auto upstream = runFinances();
    ASSERT_TRUE(upstream.has_value()) << "could not load EverythingPark.park";

    EXPECT_EQ(*withZooModule, *upstream);
    constexpr auto kColumns = static_cast<size_t>(EnumValue(ExpenditureType::count));
    ASSERT_EQ(upstream->table.size() % kColumns, 0u);
    bool anyMoney = false;
    for (size_t i = 0; i < upstream->table.size(); i++)
    {
        const auto column = static_cast<ExpenditureType>(i % kColumns);
        if (column == ExpenditureType::animalFeed || column == ExpenditureType::donations
            || column == ExpenditureType::animalTrade || column == ExpenditureType::animalEncounters)
            EXPECT_EQ(upstream->table[i], 0) << "zoo column " << EnumValue(column);
        else
            anyMoney |= upstream->table[i] != 0;
    }
    EXPECT_TRUE(anyMoney) << "the fixture should move money, or the comparison proves little";
}

// M11: without the zoo module (and its objects) neither of its staff types can be hired.
TEST_F(ZooUpstreamParity, StaffWithoutModule)
{
    useNoModules();
    gameStateInitAll(getGameState(), { 32, 32 });
    for (const auto type : { StaffType::zookeeper, StaffType::vet })
    {
        GameActions::StaffHireNewAction hire(false, type, kObjectEntryIndexNull, 0);
        gInUpdateCode = true;
        const auto result = GameActions::Execute(&hire, getGameState());
        gInUpdateCode = false;
        EXPECT_NE(result.error, GameActions::Status::ok) << EnumValue(type);
    }
    EXPECT_EQ(getGameState().entities.getEntityListCount(EntityType::staff), 0u);
}

// D-1801/D-1803: an upstream park loads no species, so no ride gate applies, with or without the zoo module.
TEST_F(ZooUpstreamParity, NotGatedOutsideZoo)
{
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    EXPECT_FALSE(context->GetSimModules().ridesHidden(gameState()));
    EXPECT_FALSE(Sim::RidesHidden(gameState()));

    useNoModules();
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    EXPECT_FALSE(context->GetSimModules().ridesHidden(gameState()));
    EXPECT_FALSE(Sim::RidesHidden(gameState()));
}

// D-1806: outside a zoo park RideCreateAction answers exactly as upstream for every loaded ride object.
TEST_F(ZooUpstreamParity, RideCreateUnchanged)
{
    const auto queryAll = [this]() {
        std::vector<GameActions::Status> statuses;
        for (ObjectEntryIndex i = 0; i < kMaxRideObjects; i++)
        {
            const auto* entry = GetRideEntryByIndex(i);
            if (entry == nullptr)
                continue;
            auto action = GameActions::RideCreateAction(
                entry->GetFirstNonNullRideType(), i, 0, 0, 0, RideInspection::every30Minutes);
            statuses.push_back(GameActions::Query(&action, gameState()).error);
        }
        return statuses;
    };
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    const auto withZooModule = queryAll();

    useNoModules();
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    const auto upstream = queryAll();

    EXPECT_GT(std::count(upstream.begin(), upstream.end(), GameActions::Status::ok), 1);
    EXPECT_EQ(withZooModule, upstream);
}

// D-1808: re-populating research in the editor adds module items after upstream's loops, with no RNG, so a park
// without species gets exactly upstream's lists and RNG state.
TEST_F(ZooUpstreamParity, EditorPopulateUnchanged)
{
    const auto populate = [this]() -> std::optional<ResearchOutcome> {
        if (!loadEverythingPark())
            return std::nullopt;
        seed();
        ResearchPopulateListRandom();
        auto& gs = gameState();
        return ResearchOutcome{ ResearchList(gs.researchItemsInvented), ResearchList(gs.researchItemsUninvented),
                                gs.researchProgressStage, gs.researchProgress, ScenarioRandState().s0,
                                ScenarioRandState().s1 };
    };
    const auto withZooModule = populate();
    ASSERT_TRUE(withZooModule.has_value()) << "could not load EverythingPark.park";

    useNoModules();
    const auto upstream = populate();
    ASSERT_TRUE(upstream.has_value()) << "could not load EverythingPark.park";

    EXPECT_FALSE(upstream->invented.empty());
    EXPECT_EQ(*withZooModule, *upstream);
}
