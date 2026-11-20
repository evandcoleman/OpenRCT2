/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The zoo's scenario objectives (D-1707) on the module objective seam (D-1706).

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/config/Config.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>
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

    ZooObjectiveFacts birthFacts(uint32_t animals, uint32_t housed, uint32_t births)
    {
        auto out = facts(animals, housed, 1, 0);
        out.births = births;
        return out;
    }
} // namespace

TEST(ZooObjectiveSpecs, RoundTripThroughTheModuleObjective)
{
    for (const auto& spec : { ZooObjectiveSpec{ ZooObjectiveKind::animalsBy, 1, 12, 0 },
                              ZooObjectiveSpec{ ZooObjectiveKind::speciesCount, 3, 4, 0 },
                              ZooObjectiveSpec{ ZooObjectiveKind::avgWelfareBy, 5, 30, kWelfare70 },
                              ZooObjectiveSpec{ ZooObjectiveKind::birthsBy, 3, 24, 18 } })
    {
        const auto objective = MakeZooObjective(spec);
        EXPECT_EQ(objective.Type, ObjectiveType::module);
        EXPECT_EQ(ZooObjectiveFromObjective(objective), spec);
    }
}

// M21 (D-3111): "N species, one of them in an aviary".
TEST(ZooObjectiveSpecs, ARequiredExhibitKindRoundTrips)
{
    ZooObjectiveSpec spec{ ZooObjectiveKind::speciesCount, 2, 5, 0 };
    spec.requiredKind = ExhibitKind::aviary;
    EXPECT_EQ(ZooObjectiveFromObjective(MakeZooObjective(spec)), spec);
    spec.requiredKind = ExhibitKind::pen;
    EXPECT_EQ(ZooObjectiveFromObjective(MakeZooObjective(spec)), spec) << "pen is a kind too, not 'none'";
    spec.requiredKind = std::nullopt;
    EXPECT_FALSE(ZooObjectiveFromObjective(MakeZooObjective(spec))->requiredKind.has_value());

    Objective odd = MakeZooObjective({ ZooObjectiveKind::speciesCount, 2, 5, 0 });
    odd.Currency = Objective::packModuleCurrency(static_cast<uint8_t>(ZooObjectiveKind::speciesCount), 200);
    EXPECT_FALSE(ZooObjectiveFromObjective(odd)->requiredKind.has_value()) << "a byte naming no kind asks for none";
}

TEST(ZooObjectiveRules, SpeciesInAnAviaryNeedsABirdInAnAviary)
{
    ZooObjectiveSpec spec{ ZooObjectiveKind::speciesCount, kYear, 3, 0 };
    spec.requiredKind = ExhibitKind::aviary;
    auto enough = facts(6, 6, 3, 0);
    EXPECT_FALSE(IsZooObjectiveMet(spec, enough)) << "three species and no aviary";
    EXPECT_EQ(ZooObjectiveProgress(spec, enough), 0u);
    enough.speciesInKind[static_cast<size_t>(ExhibitKind::aviary)] = 1;
    EXPECT_TRUE(IsZooObjectiveMet(spec, enough));
    auto few = facts(4, 4, 2, 0);
    few.speciesInKind[static_cast<size_t>(ExhibitKind::aviary)] = 1;
    EXPECT_FALSE(IsZooObjectiveMet(spec, few)) << "an aviary but too few species";
    EXPECT_EQ(ZooObjectiveProgress(spec, few), 666u);
    spec.requiredKind = std::nullopt;
    EXPECT_TRUE(IsZooObjectiveMet(spec, facts(6, 6, 3, 0))) << "no kind asked for";
}

// D-3455: Fernley's "24 births, 18 housed, and one species in an aquarium tank".
TEST(ZooObjectiveSpecs, BirthsByKeepsItsHousedFloorBesideARequiredKind)
{
    ZooObjectiveSpec spec{ ZooObjectiveKind::birthsBy, 3, 24, 18 };
    spec.requiredKind = ExhibitKind::tank;
    EXPECT_EQ(ZooObjectiveFromObjective(MakeZooObjective(spec)), spec);
    spec.requiredKind = std::nullopt;
    EXPECT_EQ(ZooObjectiveFromObjective(MakeZooObjective(spec)), spec) << "none still round-trips";
}

TEST(ZooObjectiveRules, BirthsByWithATankNeedsASpeciesInATank)
{
    ZooObjectiveSpec spec{ ZooObjectiveKind::birthsBy, kYear, 24, 18 };
    spec.requiredKind = ExhibitKind::tank;
    auto done = birthFacts(20, 20, 24);
    EXPECT_FALSE(IsZooObjectiveMet(spec, done)) << "the births and the animals, but no tank";
    EXPECT_EQ(ZooObjectiveProgress(spec, done), 0u);
    done.speciesInKind[static_cast<size_t>(ExhibitKind::tank)] = 1;
    EXPECT_TRUE(IsZooObjectiveMet(spec, done));
    auto fewBirths = birthFacts(20, 20, 12);
    fewBirths.speciesInKind[static_cast<size_t>(ExhibitKind::tank)] = 1;
    EXPECT_FALSE(IsZooObjectiveMet(spec, fewBirths)) << "a tank but too few births";
    EXPECT_EQ(ZooObjectiveProgress(spec, fewBirths), 500u);
}

TEST(ZooObjectiveSpecs, OtherObjectivesAreNotTheZoos)
{
    Objective guests{};
    guests.Type = ObjectiveType::guestsBy;
    EXPECT_FALSE(ZooObjectiveFromObjective(guests).has_value());

    for (uint8_t kind : { 0, 5, 200 })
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

// M12 (D-2204): births since the scenario started, with at least the argument's number of animals in enclosures.
TEST(ZooObjectiveRules, BirthsByNeedsHousedArgument)
{
    const ZooObjectiveSpec births{ ZooObjectiveKind::birthsBy, kYear, 24, 18 };
    EXPECT_TRUE(IsZooObjectiveMet(births, birthFacts(20, 18, 24)));
    EXPECT_FALSE(IsZooObjectiveMet(births, birthFacts(20, 17, 30))) << "too few housed";
    EXPECT_FALSE(IsZooObjectiveMet(births, birthFacts(20, 20, 23))) << "too few births";
    EXPECT_TRUE(IsZooObjectiveMet(ZooObjectiveSpec{ ZooObjectiveKind::birthsBy, kYear, 2, 0 }, birthFacts(0, 0, 2)))
        << "no housed floor";
    EXPECT_EQ(ZooObjectiveProgress(births, birthFacts(20, 9, 24)), 500u) << "9 of 18 housed";
    EXPECT_EQ(ZooObjectiveProgress(births, birthFacts(20, 18, 6)), 250u) << "6 of 24 births";
    EXPECT_EQ(ZooObjectiveKindName(ZooObjectiveKind::birthsBy), "birthsBy");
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

TEST(ZooObjectiveTiming, BirthsByDecidedAtDeadline)
{
    const ZooObjectiveSpec spec{ ZooObjectiveKind::birthsBy, kYear, 4, 2 };
    const auto met = birthFacts(3, 3, 4);
    const auto unmet = birthFacts(3, 3, 3);
    EXPECT_EQ(EvaluateZooObjective(spec, met, kDeadline - 1, false), ObjectiveStatus::undecided);
    EXPECT_EQ(EvaluateZooObjective(spec, met, kDeadline, false), ObjectiveStatus::success);
    EXPECT_EQ(EvaluateZooObjective(spec, unmet, kDeadline, false), ObjectiveStatus::failure);
    EXPECT_EQ(EvaluateZooObjective(spec, met, 1, true), ObjectiveStatus::success);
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

    static constexpr LifecycleTotals kPlayedLifecycle{ 30, 4, 2 };
    static constexpr CareTotals kPlayedCare{ 6, 5, 4, 3, 2, 1 };

    // Fernley's births target with no housed floor, so births alone decide it.
    static ZooObjectiveSpec births24()
    {
        return { ZooObjectiveKind::birthsBy, kYear, 24, 0 };
    }

    // The totals of a zoo that has been played for a while.
    void playedTotals()
    {
        GetZooState(gameState()).lifecycleTotals = kPlayedLifecycle;
        GetZooState(gameState()).careTotals = kPlayedCare;
    }

    MemoryStream save()
    {
        MemoryStream ms;
        ParkFileExporter exporter;
        exporter.Export(gameState(), ms, kParkFileNetCompressionLevel);
        ms.SetPosition(0);
        return ms;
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
    auto expected = facts(3, 3, 2, 600);
    expected.speciesInKind[static_cast<size_t>(ExhibitKind::pen)] = 2; // both species live in ordinary pens
    EXPECT_EQ(CollectZooObjectiveFacts(gameState()), expected);
    escapeOne();
    const auto escaped = CollectZooObjectiveFacts(gameState());
    EXPECT_EQ(escaped.animals, 3u);
    EXPECT_EQ(escaped.housedAnimals, 2u);
    EXPECT_EQ(escaped.welfareSum, 400u);
}

// M12 (D-2204): births are the zoo's lifecycle births; a starter scenario starts with none.
TEST_F(ZooObjective, BirthsByCountsFromScenarioStart)
{
    const auto& scenario = StarterScenarios().front();
    ASSERT_TRUE(context->LoadParkFromFile(
        std::string(ZOO_SOURCE_DATA_DIR) + "/scenarios/" + std::string(scenario.id) + ".park", false, true));
    EXPECT_EQ(CollectZooObjectiveFacts(gameState()).births, 0u);
    GetZooState(gameState()).lifecycleTotals.births = 7;
    EXPECT_EQ(CollectZooObjectiveFacts(gameState()).births, 7u);
}

// M12 review (D-2214): a played zoo's totals (30 births, deaths, sales, care) are its own history, not the new
// scenario's. Converting it (the editor's convert path runs ScenarioReset) or loading it as a scenario starts them at
// zero, so a birthsBy 24 objective is not won before day 1.
TEST_F(ZooObjective, ConvertingAPlayedSaveStartsTheTotalsAtZero)
{
    buildPark();
    playedTotals();
    ASSERT_TRUE(IsZooObjectiveMet(births24(), CollectZooObjectiveFacts(gameState())));

    ScenarioReset(gameState());

    EXPECT_EQ(GetZooState(gameState()).lifecycleTotals, LifecycleTotals{});
    EXPECT_EQ(GetZooState(gameState()).careTotals, CareTotals{});
    EXPECT_EQ(CollectZooObjectiveFacts(gameState()).births, 0u);
    EXPECT_FALSE(IsZooObjectiveMet(births24(), CollectZooObjectiveFacts(gameState())));
}

TEST_F(ZooObjective, APlayedSaveLoadedAsAScenarioStartsTheTotalsAtZero)
{
    buildPark();
    playedTotals();
    auto ms = save();

    ASSERT_TRUE(context->LoadParkFromStream(&ms, "", false, true));

    EXPECT_EQ(GetZooState(gameState()).lifecycleTotals, LifecycleTotals{});
    EXPECT_EQ(GetZooState(gameState()).careTotals, CareTotals{});
    EXPECT_FALSE(IsZooObjectiveMet(births24(), CollectZooObjectiveFacts(gameState())));
}

TEST_F(ZooObjective, AMidGameSaveKeepsItsTotals)
{
    buildPark();
    playedTotals();
    auto ms = save();
    GetZooState(gameState()).lifecycleTotals = {};
    GetZooState(gameState()).careTotals = {};

    ASSERT_TRUE(context->LoadParkFromStream(&ms, ""));

    EXPECT_EQ(GetZooState(gameState()).lifecycleTotals, kPlayedLifecycle);
    EXPECT_EQ(GetZooState(gameState()).careTotals, kPlayedCare);
    EXPECT_TRUE(IsZooObjectiveMet(births24(), CollectZooObjectiveFacts(gameState())));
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
    const auto births = describe({ ZooObjectiveKind::birthsBy, kYear, 24, 18 });
    EXPECT_NE(births.find("at least 24 animals born"), std::string::npos) << births;
    EXPECT_NE(births.find("at least 18 animals living in enclosures"), std::string::npos) << births;
}
