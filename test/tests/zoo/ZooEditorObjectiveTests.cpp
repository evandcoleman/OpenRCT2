/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-1713, D-1809: zoo objectives in the scenario editor, described as module objective options with argument specs.

#include "../TestData.h"
#include "ZooTestFixture.h"

#include <filesystem>
#include <openrct2/Context.h>
#include <openrct2/Date.h>
#include <openrct2/GameState.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/scenario/ScenarioObjective.h>
#include <openrct2/sim/ObjectiveOption.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/scenario/ZooObjectives.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Sim;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // One pen with a capybara, a meerkat and a flamingo: three species housed.
    void BuildThreeSpeciesPark(GameState_t& gameState, IContext& context)
    {
        auto result = ScriptedParkBuilder(gameState, context)
                          .map(16, 16)
                          .flatLand(14)
                          .ownAll()
                          .fenceRect({ 3, 3 }, { 9, 9 })
                          .animal({ 4, 4 }, "zoo.animal.capybara")
                          .animal({ 6, 6 }, "zoo.animal.meerkat")
                          .animal({ 8, 8 }, "zoo.animal.flamingo")
                          .openPark()
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    const ObjectiveArgSpec* ArgFor(const ModuleObjectiveOption& option, ObjectiveField field)
    {
        for (const auto& arg : option.args)
        {
            if (arg.field == field)
                return &arg;
        }
        return nullptr;
    }
} // namespace

class ZooEditorObjective : public ZooTestFixture
{
};

TEST_F(ZooEditorObjective, OptionsDescribeEachKind)
{
    ASSERT_TRUE(context->LoadParkFromFile(TestData::GetParkPath("EverythingPark.park")));
    EXPECT_TRUE(context->GetSimModules().objectiveOptions(gameState()).empty()) << "not offered outside a zoo park";

    seed();
    BuildThreeSpeciesPark(gameState(), *context);
    const auto options = context->GetSimModules().objectiveOptions(gameState());
    ASSERT_EQ(options.size(), 4u);
    const ZooObjectiveKind kinds[] = { ZooObjectiveKind::animalsBy, ZooObjectiveKind::speciesCount,
                                       ZooObjectiveKind::avgWelfareBy, ZooObjectiveKind::birthsBy };
    for (size_t i = 0; i < options.size(); i++)
    {
        const auto& option = options[i];
        const auto spec = ZooObjectiveFromObjective(option.initial);
        ASSERT_TRUE(spec.has_value()) << i;
        EXPECT_EQ(spec->kind, kinds[i]);
        EXPECT_NE(option.name, StringId{});
        EXPECT_EQ(FindObjectiveOption(options, option.initial), &option);
        for (const auto& arg : option.args)
        {
            const auto value = GetObjectiveArg(option.initial, arg.field);
            EXPECT_GE(value, arg.min) << i;
            EXPECT_LE(value, arg.max) << i;
            EXPECT_NE(arg.label, StringId{});
        }
        const auto* target = ArgFor(option, ObjectiveField::numGuests);
        const auto* year = ArgFor(option, ObjectiveField::year);
        ASSERT_NE(target, nullptr);
        ASSERT_NE(year, nullptr);
        EXPECT_EQ(option.args[1].field, ObjectiveField::year) << "the date stays on the second row, as upstream";
        EXPECT_EQ(year->min, 1);
        EXPECT_EQ(year->max, 25);
        EXPECT_EQ(target->min, 1);
        EXPECT_EQ(target->max, kinds[i] == ZooObjectiveKind::speciesCount ? 32 : 500);
        const auto* welfare = ArgFor(option, ObjectiveField::moduleArg);
        EXPECT_EQ(welfare != nullptr, kinds[i] == ZooObjectiveKind::avgWelfareBy || kinds[i] == ZooObjectiveKind::birthsBy);
        if (welfare != nullptr && kinds[i] == ZooObjectiveKind::birthsBy)
        {
            // M12 (D-2204): the births kind's argument is a housed-animals floor, counted, not a percentage.
            EXPECT_EQ(welfare->min, 0);
            EXPECT_EQ(welfare->max, 255);
            EXPECT_EQ(welfare->step, 1);
            EXPECT_EQ(welfare->display, ObjectiveArgDisplay::count);
        }
        else if (welfare != nullptr)
        {
            EXPECT_EQ(welfare->min, 0);
            EXPECT_EQ(welfare->max, 255);
            EXPECT_EQ(welfare->step, 8);
            EXPECT_EQ(welfare->display, ObjectiveArgDisplay::percentOfUnit8);
        }
    }
    Scenario::Objective upstream{};
    upstream.Type = Scenario::ObjectiveType::guestsBy;
    EXPECT_EQ(FindObjectiveOption(options, upstream), nullptr);
}

TEST_F(ZooEditorObjective, BirthsFloorEditKeepsTheRequiredKind)
{
    const ObjectiveArgSpec floor{ 1, ObjectiveField::moduleArg, ObjectiveArgDisplay::count, 0, 255, 1 };
    ZooObjectiveSpec spec{ ZooObjectiveKind::birthsBy, 3, 10, 2 };
    spec.requiredKind = ExhibitKind::tank;
    auto objective = MakeZooObjective(spec);
    EXPECT_TRUE(ApplyObjectiveArg(objective, floor, 4));
    const auto edited = ZooObjectiveFromObjective(objective);
    ASSERT_TRUE(edited.has_value());
    EXPECT_EQ(edited->welfare, 6);
    EXPECT_EQ(edited->requiredKind, std::optional<ExhibitKind>{ ExhibitKind::tank }) << "the floor edit keeps the tank";
}

TEST_F(ZooEditorObjective, BirthsFloorEditWithNoKindStaysNoKind)
{
    const ObjectiveArgSpec floor{ 1, ObjectiveField::moduleArg, ObjectiveArgDisplay::count, 0, 255, 1 };
    auto objective = MakeZooObjective({ ZooObjectiveKind::birthsBy, 3, 10, 2 });
    EXPECT_TRUE(ApplyObjectiveArg(objective, floor, 4));
    const auto edited = ZooObjectiveFromObjective(objective);
    ASSERT_TRUE(edited.has_value());
    EXPECT_EQ(edited->welfare, 6);
    EXPECT_FALSE(edited->requiredKind.has_value());
}

TEST_F(ZooEditorObjective, ApplyArgClampsToSpec)
{
    const ObjectiveArgSpec welfare{ 1, ObjectiveField::moduleArg, ObjectiveArgDisplay::percentOfUnit8, 0, 255, 8 };
    auto objective = MakeZooObjective({ ZooObjectiveKind::avgWelfareBy, 2, 10, 240 });
    EXPECT_TRUE(ApplyObjectiveArg(objective, welfare, 1));
    EXPECT_EQ(GetObjectiveArg(objective, ObjectiveField::moduleArg), 248);
    EXPECT_TRUE(ApplyObjectiveArg(objective, welfare, 1));
    EXPECT_EQ(GetObjectiveArg(objective, ObjectiveField::moduleArg), 255) << "clamped to the maximum";
    EXPECT_FALSE(ApplyObjectiveArg(objective, welfare, 1)) << "already at the maximum";
    EXPECT_EQ(ZooObjectiveFromObjective(objective)->kind, ZooObjectiveKind::avgWelfareBy) << "the kind is kept";

    const ObjectiveArgSpec year{ 1, ObjectiveField::year, ObjectiveArgDisplay::date, 1, 25, 1 };
    EXPECT_TRUE(ApplyObjectiveArg(objective, year, -1));
    EXPECT_EQ(objective.Year, 1);
    EXPECT_FALSE(ApplyObjectiveArg(objective, year, -1));
    EXPECT_EQ(objective.Year, 1);
    EXPECT_TRUE(ApplyObjectiveArg(objective, year, 100));
    EXPECT_EQ(objective.Year, 25);

    const ObjectiveArgSpec target{ 1, ObjectiveField::numGuests, ObjectiveArgDisplay::count, 1, 500, 1 };
    EXPECT_TRUE(ApplyObjectiveArg(objective, target, -1000));
    EXPECT_EQ(objective.NumGuests, 1);
}

// Set "3 species by year 2" the way the editor window does, save it as a scenario, play it, and win (D-1707).
TEST_F(ZooEditorObjective, EditedObjectiveSavesAndChecks)
{
    seed();
    BuildThreeSpeciesPark(gameState(), *context);
    const auto options = context->GetSimModules().objectiveOptions(gameState());
    ASSERT_EQ(options.size(), 4u);
    const auto& species = options[1];
    auto& objective = gameState().scenarioOptions.objective;
    objective = species.initial;
    const auto* target = ArgFor(species, ObjectiveField::numGuests);
    const auto* year = ArgFor(species, ObjectiveField::year);
    ASSERT_TRUE(target != nullptr && year != nullptr);
    ApplyObjectiveArg(objective, *target, (3 - GetObjectiveArg(objective, ObjectiveField::numGuests)) / target->step);
    ApplyObjectiveArg(objective, *year, (2 - GetObjectiveArg(objective, ObjectiveField::year)) / year->step);
    ASSERT_EQ((ZooObjectiveSpec{ ZooObjectiveKind::speciesCount, 2, 3, 0 }), ZooObjectiveFromObjective(objective));

    const auto path = (std::filesystem::temp_directory_path() / "zoo-editor-objective.park").string();
    {
        FileStream fs(path, FileMode::write);
        ParkFileExporter().Export(gameState(), fs, kParkFileSaveCompressionLevel);
    }
    ASSERT_TRUE(context->LoadParkFromFile(path, false, true));
    std::filesystem::remove(path);
    EXPECT_EQ((ZooObjectiveSpec{ ZooObjectiveKind::speciesCount, 2, 3, 0 }),
              ZooObjectiveFromObjective(gameState().scenarioOptions.objective));

    gameState().scenarioCompletedCompanyValue = kMoney64Undefined;
    const uint32_t deadline = MONTH_COUNT * 2; // the month after October of year 2
    gameState().date = Date{ deadline, 0 };
    ScenarioUpdate(gameState());
    EXPECT_NE(gameState().scenarioCompletedCompanyValue, kMoney64Undefined);
    EXPECT_NE(gameState().scenarioCompletedCompanyValue, kCompanyValueOnFailedObjective);
}
