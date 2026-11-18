/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The zoo's scenario objectives (D-1707) on the module objective seam (D-1706).

#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/config/Config.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/scenario/ZooObjectives.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Scenario;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint8_t kYear = 2;
    constexpr uint32_t kDeadline = MONTH_COUNT * kYear; // the month after October of year 2
    constexpr uint8_t kWelfare70 = 179;                 // 70% of 255, rounded

    ZooObjectiveFacts facts(uint32_t animals, uint32_t housed, uint32_t species, uint64_t welfareSum)
    {
        return ZooObjectiveFacts{ animals, housed, species, welfareSum };
    }
} // namespace

TEST(ZooObjectiveSpecs, RoundTripThroughTheModuleObjective)
{
    for (const auto& spec : { ZooObjectiveSpec{ ZooObjectiveKind::animalsBy, 1, 12, 0 },
                              ZooObjectiveSpec{ ZooObjectiveKind::speciesCount, 3, 4, 0 },
                              ZooObjectiveSpec{ ZooObjectiveKind::avgWelfareBy, 5, 30, kWelfare70 } })
    {
        const auto objective = MakeZooObjective(spec);
        EXPECT_EQ(objective.Type, ObjectiveType::module);
        EXPECT_EQ(ZooObjectiveFromObjective(objective), spec);
    }
}

TEST(ZooObjectiveSpecs, OtherObjectivesAreNotTheZoos)
{
    Objective guests{};
    guests.Type = ObjectiveType::guestsBy;
    EXPECT_FALSE(ZooObjectiveFromObjective(guests).has_value());

    for (uint8_t kind : { 0, 4, 200 })
    {
        Objective unknown{};
        unknown.Type = ObjectiveType::module;
        unknown.Currency = Objective::packModuleCurrency(kind, 0);
        EXPECT_FALSE(ZooObjectiveFromObjective(unknown).has_value()) << int{ kind };
    }
}

TEST(ZooObjectiveRules, EachKindCountsWhatItNames)
{
    const ZooObjectiveSpec animals{ ZooObjectiveKind::animalsBy, kYear, 3, 0 };
    EXPECT_TRUE(IsZooObjectiveMet(animals, facts(3, 3, 1, 0)));
    EXPECT_FALSE(IsZooObjectiveMet(animals, facts(3, 2, 1, 0))) << "escaped animals do not count";

    const ZooObjectiveSpec species{ ZooObjectiveKind::speciesCount, kYear, 2, 0 };
    EXPECT_TRUE(IsZooObjectiveMet(species, facts(2, 2, 2, 0)));
    EXPECT_FALSE(IsZooObjectiveMet(species, facts(5, 5, 1, 0)));
}

TEST(ZooObjectiveRules, AverageWelfareCountsEscapedAnimalsAsZero)
{
    const ZooObjectiveSpec welfare{ ZooObjectiveKind::avgWelfareBy, kYear, 2, 200 };
    EXPECT_TRUE(IsZooObjectiveMet(welfare, facts(2, 2, 1, 400)));
    EXPECT_FALSE(IsZooObjectiveMet(welfare, facts(2, 2, 1, 399)));
    // Two housed at 255 and one escaped: mean 170 < 200.
    EXPECT_FALSE(IsZooObjectiveMet(welfare, facts(3, 2, 1, 510)));
    EXPECT_FALSE(IsZooObjectiveMet(welfare, facts(1, 1, 1, 255))) << "too few animals";
    EXPECT_FALSE(IsZooObjectiveMet(ZooObjectiveSpec{ ZooObjectiveKind::avgWelfareBy, kYear, 0, 0 }, facts(0, 0, 0, 0)))
        << "an empty zoo has no average";
}

// M12 (D-2202): how far a run got towards its objective, per mille, capped at 1000; for the difficulty curve (B4).
TEST(ZooSimStats, ObjectiveProgressPerKind)
{
    const ZooObjectiveSpec animals{ ZooObjectiveKind::animalsBy, kYear, 10, 0 };
    EXPECT_EQ(ZooObjectiveProgress(animals, facts(5, 4, 1, 0)), 400u) << "housed animals only";
    EXPECT_EQ(ZooObjectiveProgress(animals, facts(12, 12, 1, 0)), 1000u) << "capped";

    const ZooObjectiveSpec species{ ZooObjectiveKind::speciesCount, kYear, 4, 0 };
    EXPECT_EQ(ZooObjectiveProgress(species, facts(9, 9, 3, 0)), 750u);

    // The lower of the two parts: housed animals against the target, mean welfare against the bar.
    const ZooObjectiveSpec welfare{ ZooObjectiveKind::avgWelfareBy, kYear, 10, 200 };
    EXPECT_EQ(ZooObjectiveProgress(welfare, facts(10, 10, 1, 1000)), 500u) << "mean 100 of 200";
    EXPECT_EQ(ZooObjectiveProgress(welfare, facts(5, 5, 1, 1000)), 500u) << "5 of 10 animals";
    EXPECT_EQ(ZooObjectiveProgress(welfare, facts(10, 10, 1, 2550)), 1000u);
    EXPECT_EQ(ZooObjectiveProgress(welfare, facts(0, 0, 0, 0)), 0u) << "an empty zoo";

    EXPECT_EQ(ZooObjectiveProgress(ZooObjectiveSpec{}, facts(5, 5, 1, 0)), 0u) << "none";
}

TEST(ZooObjectiveTiming, DecidedAtTheDeadlineLikeGuestsBy)
{
    const ZooObjectiveSpec spec{ ZooObjectiveKind::animalsBy, kYear, 3, 0 };
    const auto met = facts(3, 3, 1, 0);
    const auto unmet = facts(1, 1, 1, 0);

    EXPECT_EQ(EvaluateZooObjective(spec, met, kDeadline - 1, false), ObjectiveStatus::undecided);
    EXPECT_EQ(EvaluateZooObjective(spec, unmet, kDeadline - 1, false), ObjectiveStatus::undecided);
    EXPECT_EQ(EvaluateZooObjective(spec, met, kDeadline, false), ObjectiveStatus::success);
    EXPECT_EQ(EvaluateZooObjective(spec, unmet, kDeadline, false), ObjectiveStatus::failure);
    // Past the deadline (a scenario left running) nothing changes, as with guestsBy.
    EXPECT_EQ(EvaluateZooObjective(spec, met, kDeadline + 1, false), ObjectiveStatus::undecided);
}

TEST(ZooObjectiveTiming, EarlyCompletionSucceedsAsSoonAsMetButFailsOnlyAtTheDeadline)
{
    const ZooObjectiveSpec spec{ ZooObjectiveKind::speciesCount, kYear, 2, 0 };
    EXPECT_EQ(EvaluateZooObjective(spec, facts(2, 2, 2, 0), 1, true), ObjectiveStatus::success);
    EXPECT_EQ(EvaluateZooObjective(spec, facts(2, 2, 1, 0), 1, true), ObjectiveStatus::undecided);
    EXPECT_EQ(EvaluateZooObjective(spec, facts(2, 2, 1, 0), kDeadline, true), ObjectiveStatus::failure);
}

class ZooObjective : public ZooTestFixture
{
protected:
    // One fenced pen holding two capybaras and a meerkat; welfare set by hand.
    void buildPark()
    {
        seed();
        ScriptedParkBuilder builder(gameState(), *context);
        const auto result = builder.map(16, 16)
                                .flatLand(14)
                                .ownAll()
                                .fenceRect({ 4, 4 }, { 8, 8 })
                                .animal({ 5, 5 }, "zoo.animal.capybara")
                                .animal({ 6, 6 }, "zoo.animal.capybara")
                                .animal({ 7, 5 }, "zoo.animal.meerkat")
                                .openPark()
                                .finish();
        ASSERT_TRUE(result.success) << result.error;
        for (auto* animal : EntityList<Animal>())
            animal->welfare = 200;
        gameState().scenarioCompletedCompanyValue = kMoney64Undefined;
    }

    void setObjective(const ZooObjectiveSpec& spec)
    {
        gameState().scenarioOptions.objective = MakeZooObjective(spec);
    }

    void escapeOne()
    {
        for (auto* animal : EntityList<Animal>())
        {
            animal->state = AnimalState::unhoused;
            return;
        }
    }

    void monthStart(uint32_t monthsElapsed)
    {
        gameState().date = Date{ monthsElapsed, 0 };
        ScenarioUpdate(gameState());
    }
};

TEST_F(ZooObjective, FactsComeFromTheAnimals)
{
    buildPark();
    EXPECT_EQ(CollectZooObjectiveFacts(gameState()), facts(3, 3, 2, 600));
    escapeOne();
    const auto escaped = CollectZooObjectiveFacts(gameState());
    EXPECT_EQ(escaped.animals, 3u);
    EXPECT_EQ(escaped.housedAnimals, 2u);
    EXPECT_EQ(escaped.welfareSum, 400u);
}

TEST_F(ZooObjective, MetObjectiveCompletesTheScenarioAtTheDeadline)
{
    buildPark();
    setObjective({ ZooObjectiveKind::speciesCount, kYear, 2, 0 });
    monthStart(kDeadline - 1);
    EXPECT_EQ(gameState().scenarioCompletedCompanyValue, kMoney64Undefined);
    monthStart(kDeadline);
    EXPECT_NE(gameState().scenarioCompletedCompanyValue, kMoney64Undefined);
    EXPECT_NE(gameState().scenarioCompletedCompanyValue, kCompanyValueOnFailedObjective);
}

TEST_F(ZooObjective, UnmetObjectiveFailsTheScenarioAtTheDeadline)
{
    buildPark();
    setObjective({ ZooObjectiveKind::avgWelfareBy, kYear, 3, kWelfare70 });
    escapeOne();
    monthStart(kDeadline);
    EXPECT_EQ(gameState().scenarioCompletedCompanyValue, kCompanyValueOnFailedObjective);
}

TEST_F(ZooObjective, EarlyCompletionFollowsTheOption)
{
    buildPark();
    setObjective({ ZooObjectiveKind::animalsBy, kYear, 3, 0 });
    auto& allowEarly = Config::Get().general.allowEarlyCompletion;
    const auto saved = allowEarly;
    allowEarly = true;
    monthStart(1);
    allowEarly = saved;
    EXPECT_NE(gameState().scenarioCompletedCompanyValue, kMoney64Undefined);
    EXPECT_NE(gameState().scenarioCompletedCompanyValue, kCompanyValueOnFailedObjective);
}

TEST_F(ZooObjective, DescribedInWords)
{
    LanguageOpen(LANGUAGE_ENGLISH_UK);
    const auto describe = [this](const ZooObjectiveSpec& spec) {
        Formatter ft;
        EXPECT_TRUE(context->GetSimModules().formatObjective(MakeZooObjective(spec), ft));
        return FormatStringIDLegacy(STR_OBJECTIVE_MODULE, ft.Data());
    };
    EXPECT_NE(describe({ ZooObjectiveKind::animalsBy, kYear, 12, 0 }).find("at least 12 animals living in enclosures"),
              std::string::npos);
    EXPECT_NE(describe({ ZooObjectiveKind::speciesCount, kYear, 4, 0 }).find("at least 4 species"), std::string::npos);
    const auto welfare = describe({ ZooObjectiveKind::avgWelfareBy, kYear, 30, kWelfare70 });
    EXPECT_NE(welfare.find("at least 30 animals"), std::string::npos) << welfare;
    EXPECT_NE(welfare.find("at least 70%"), std::string::npos) << welfare;
    EXPECT_NE(welfare.find("October"), std::string::npos) << welfare;
}
