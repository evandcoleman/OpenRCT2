/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The core objective seam (D-1706) with a fake module: no zoo code involved.

#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/ParkImporter.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/scenario/ScenarioObjective.h>
#include <openrct2/scenario/ScenarioRepository.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/zoo/MinimalPark.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Scenario;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint8_t kFakeKind = 7;
    constexpr uint8_t kOtherKind = 9;
    constexpr uint8_t kFakeArg = 42;

    class FakeObjectiveModule final : public Sim::ISimModule
    {
    public:
        ObjectiveStatus status{ ObjectiveStatus::undecided };
        mutable uint32_t checks{};

        std::string_view id() const override
        {
            return "fake-objectives";
        }
        void onTick(GameState_t&) override
        {
        }
        void onReset(GameState_t&) override
        {
        }
        void onPostLoad(GameState_t&) override
        {
        }
        std::optional<ObjectiveStatus> checkObjective(
            const Objective& objective, const Park::ParkData&, const GameState_t&) const override
        {
            if (objective.Type != ObjectiveType::module || objective.moduleKind() != kFakeKind)
                return std::nullopt;
            checks++;
            return status;
        }
        bool formatObjective(const Objective& objective, Formatter& ft) const override
        {
            if (objective.Type != ObjectiveType::module || objective.moduleKind() != kFakeKind)
                return false;
            ft.Add<StringId>(STR_OBJECTIVE_GUESTS_BY);
            ft.Add<int32_t>(objective.NumGuests);
            return true;
        }
    };
} // namespace

class ZooSeamObjective : public ZooTestFixture
{
protected:
    FakeObjectiveModule* fake{};

    void SetUp() override
    {
        ZooTestFixture::SetUp();
        context.reset();
        auto modules = std::make_unique<Sim::SimModuleRegistry>();
        fake = static_cast<FakeObjectiveModule*>(&modules->add(std::make_unique<FakeObjectiveModule>()));
        context = CreateContext(
            CreatePlatformEnvironment(), Audio::CreateDummyAudioContext(), Ui::CreateDummyUiContext(), std::move(modules));
        ASSERT_TRUE(context->Initialise());
        const auto park = Zoo::CreateMinimalPark(*context, gameState(), {});
        ASSERT_TRUE(park.success) << park.error;
        setObjective(kFakeKind);
        gameState().scenarioCompletedCompanyValue = kMoney64Undefined;
    }

    void setObjective(uint8_t kind)
    {
        auto& objective = gameState().scenarioOptions.objective;
        objective.Type = ObjectiveType::module;
        objective.Year = 1;
        objective.NumGuests = 10;
        objective.Currency = Objective::packModuleCurrency(kind, kFakeArg);
    }

    // The scenario's update at the start of a month (where every objective is checked).
    void monthStart(uint32_t monthsElapsed)
    {
        gameState().date = Date{ monthsElapsed, 0 };
        ScenarioUpdate(gameState());
    }

    ObjectiveStatus check()
    {
        return gameState().scenarioOptions.objective.Check(gameState().park, gameState());
    }
};

TEST(ZooSeamObjectiveFields, ModuleParametersPackIntoCurrencyLowBytes)
{
    Objective objective{};
    objective.Currency = Objective::packModuleCurrency(3, 192);
    EXPECT_EQ(objective.moduleKind(), 3);
    EXPECT_EQ(objective.moduleArg(), 192);
    // The scenario index keeps the low 32 bits of Currency (ScenarioIndexEntry::ObjectiveArg2).
    EXPECT_EQ(static_cast<int32_t>(objective.Currency), 3 | (192 << 8));
}

TEST_F(ZooSeamObjective, CheckReturnsTheOwningModulesStatus)
{
    for (auto status : { ObjectiveStatus::undecided, ObjectiveStatus::success, ObjectiveStatus::failure })
    {
        fake->status = status;
        EXPECT_EQ(check(), status);
    }
}

TEST_F(ZooSeamObjective, SuccessReachesScenarioSuccess)
{
    fake->status = ObjectiveStatus::success;
    monthStart(1);
    EXPECT_NE(gameState().scenarioCompletedCompanyValue, kMoney64Undefined);
    EXPECT_NE(gameState().scenarioCompletedCompanyValue, kCompanyValueOnFailedObjective);
    EXPECT_EQ(gameState().scenarioCompletedCompanyValue, gameState().park.companyValue);
}

TEST_F(ZooSeamObjective, FailureReachesScenarioFailure)
{
    fake->status = ObjectiveStatus::failure;
    monthStart(1);
    EXPECT_EQ(gameState().scenarioCompletedCompanyValue, kCompanyValueOnFailedObjective);
}

TEST_F(ZooSeamObjective, UnclaimedModuleObjectiveStaysUndecided)
{
    setObjective(kOtherKind);
    fake->status = ObjectiveStatus::success;
    EXPECT_EQ(check(), ObjectiveStatus::undecided);
    monthStart(1);
    EXPECT_EQ(gameState().scenarioCompletedCompanyValue, kMoney64Undefined);
    EXPECT_EQ(fake->checks, 0u);
}

TEST_F(ZooSeamObjective, OwningModuleDescribesTheObjective)
{
    Formatter ft;
    EXPECT_TRUE(context->GetSimModules().formatObjective(gameState().scenarioOptions.objective, ft));
    setObjective(kOtherKind);
    Formatter other;
    EXPECT_FALSE(context->GetSimModules().formatObjective(gameState().scenarioOptions.objective, other));
}

TEST_F(ZooSeamObjective, UnknownObjectiveTypeLoadsAsNone)
{
    gameState().scenarioOptions.objective.Type = static_cast<ObjectiveType>(EnumValue(ObjectiveType::count) + 5);
    MemoryStream ms;
    ParkFileExporter exporter;
    exporter.Export(gameState(), ms, kParkFileNetCompressionLevel);

    // The scenario list reads the objective on its own path.
    ms.SetPosition(0);
    auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
    importer->LoadFromStream(&ms, true);
    ScenarioIndexEntry entry{};
    ASSERT_TRUE(importer->PopulateIndexEntry(&entry));
    EXPECT_EQ(entry.ObjectiveType, ObjectiveType::none);

    ms.SetPosition(0);
    ASSERT_TRUE(context->LoadParkFromStream(&ms, ""));
    EXPECT_EQ(gameState().scenarioOptions.objective.Type, ObjectiveType::none);
}

TEST_F(ZooSeamObjective, ModuleObjectiveRoundTrips)
{
    MemoryStream ms;
    ParkFileExporter exporter;
    exporter.Export(gameState(), ms, kParkFileNetCompressionLevel);
    ms.SetPosition(0);
    ASSERT_TRUE(context->LoadParkFromStream(&ms, ""));
    const auto& objective = gameState().scenarioOptions.objective;
    EXPECT_EQ(objective.Type, ObjectiveType::module);
    EXPECT_EQ(objective.moduleKind(), kFakeKind);
    EXPECT_EQ(objective.moduleArg(), kFakeArg);
    EXPECT_EQ(objective.NumGuests, 10);
}
