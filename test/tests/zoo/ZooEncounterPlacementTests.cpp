/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M23a step 6 (D-3303, D-3315): where the encounter hatch may be placed, and how it is researched. The placement is
// checked through the real WallPlaceAction Query, so the server and every peer decide alike. Plain fences are never
// refused. The research gate shows the group as "Care & enrichment" through the category remap and label seam.

#include "ZooTestFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/Cheats.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/scenery/WallPlaceAction.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

#include <variant>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kHatchId = "zoo.wall.encounter_kiosk";
    constexpr std::string_view kEncountersGroupId = "zoo.scenery_group.encounters";
    constexpr std::string_view kCareGroupId = "zoo.scenery_group.care";
    constexpr std::string_view kSteelId = "zoo.wall.fence_steel";
    constexpr std::string_view kNetId = "zoo.wall.net";

    constexpr uint8_t kLandHeight = 14;
    constexpr int32_t kGroundZ = kLandHeight * kCoordsZStep;
    // A footpath along y = 3 and a pen at x 4..9, y 4..8 with three gaps: (6, 4) faces the path, (6, 8) faces open ground.
    constexpr TileCoordsXY kPenMin{ 4, 4 };
    constexpr TileCoordsXY kPenMax{ 9, 8 };
    constexpr TileCoordsXY kPathGap{ 6, 4 };
    constexpr TileCoordsXY kFarGap{ 6, 8 };
    constexpr Direction kTowardPath = 3; // from (6, 4) to the path at (6, 3)
    constexpr Direction kSouth = 1;
    constexpr Direction kEast = 2;
    constexpr TileCoordsXY kPathTile{ 6, 3 };

    bool messageIs(const GameActions::Result& result, StringId id)
    {
        const auto* message = std::get_if<StringId>(&result.errorMessage);
        return message != nullptr && *message == id;
    }

    std::string describe(const GameActions::Result& result)
    {
        return "status " + std::to_string(static_cast<int32_t>(result.error)) + ": " + result.getErrorMessage();
    }

    // The scene a test changes and puts back.
    class ScopedScene
    {
    public:
        explicit ScopedScene(LegacyScene scene)
            : _was(gLegacyScene)
        {
            gLegacyScene = scene;
        }
        ~ScopedScene()
        {
            gLegacyScene = _was;
        }
        ScopedScene(const ScopedScene&) = delete;
        ScopedScene& operator=(const ScopedScene&) = delete;

    private:
        LegacyScene _was;
    };
} // namespace

class ZooEncounterPlacement : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        seed();
    }

    // The pen of steel fence with its three gaps, and `ring` (steel or net) as the boundary; `uninvented` leaves the
    // encounters group uninvented.
    void buildPark(std::string_view ring = kSteelId, bool uninvented = false)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(kLandHeight).ownAll().pathLine({ 3, 3 }, { 10, 3 });
        builder.fenceRect(kPenMin, kPenMax, ring).removeFence(kPathGap, kTowardPath);
        if (ring == kSteelId)
            builder.removeFence(kFarGap, kSouth); // a net ring stays closed, or it is not an aviary
        builder.loadObject(ScriptedParkBuilder::kDefaultSpecies);
        if (uninvented)
            builder.uninventedSceneryGroup(kEncountersGroupId);
        const auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    GameActions::Result queryWall(std::string_view wallId, const TileCoordsXY& tile, Direction edge)
    {
        const auto index = context->GetObjectManager().GetLoadedObjectEntryIndex(wallId);
        const GameActions::WallPlaceAction place(
            index, { tile.toCoordsXY(), kGroundZ }, edge, Drawing::Colour::black, Drawing::Colour::black,
            Drawing::Colour::black);
        return GameActions::Query(&place, gameState());
    }
};

TEST_F(ZooEncounterPlacement, AHatchBetweenAPathAndAPenIsPlaced)
{
    buildPark();
    const auto result = queryWall(kHatchId, kPathGap, kTowardPath);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooEncounterPlacement, AHatchOnThePathsOwnTileIsPlacedToo)
{
    buildPark();
    const auto result = queryWall(kHatchId, kPathTile, kSouth);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooEncounterPlacement, AnUninventedHatchIsRefused)
{
    buildPark(kSteelId, true);
    const auto result = queryWall(kHatchId, kPathGap, kTowardPath);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_TRUE(messageIs(result, STR_ZOO_HATCH_NOT_RESEARCHED)) << describe(result);
}

TEST_F(ZooEncounterPlacement, TheScenarioEditorPlacesAnUninventedHatch)
{
    buildPark(kSteelId, true);
    const ScopedScene editor(LegacyScene::scenarioEditor);
    const auto result = queryWall(kHatchId, kPathGap, kTowardPath);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooEncounterPlacement, IgnoreResearchStatusPlacesAnUninventedHatch)
{
    buildPark(kSteelId, true);
    gameState().cheats.ignoreResearchStatus = true;
    const auto result = queryWall(kHatchId, kPathGap, kTowardPath);
    gameState().cheats.ignoreResearchStatus = false;
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooEncounterPlacement, AHatchWithNoPathOnEitherSideIsRefused)
{
    buildPark();
    const auto result = queryWall(kHatchId, kFarGap, kSouth);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_TRUE(messageIs(result, STR_ZOO_HATCH_NEEDS_PATH)) << describe(result);
}

TEST_F(ZooEncounterPlacement, AHatchBetweenTwoPathTilesIsRefused)
{
    buildPark();
    const auto result = queryWall(kHatchId, { 5, 3 }, kEast);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_TRUE(messageIs(result, STR_ZOO_HATCH_NEEDS_PATH)) << describe(result);
}

TEST_F(ZooEncounterPlacement, AHatchOnAnAviaryIsRefused)
{
    buildPark(kNetId);
    const auto result = queryWall(kHatchId, kPathGap, kTowardPath);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_TRUE(messageIs(result, STR_ZOO_HATCH_ON_AVIARY)) << describe(result);
}

// Plain fences are never refused, wherever they stand: a pen's far side has no path, and the gap facing the path is one a hatch would take.
TEST_F(ZooEncounterPlacement, PlainFencesAreNeverRefused)
{
    buildPark(kSteelId, true);
    EXPECT_EQ(queryWall(kSteelId, kFarGap, kSouth).error, GameActions::Status::ok);
    EXPECT_EQ(queryWall(kSteelId, kPathGap, kTowardPath).error, GameActions::Status::ok);
}

TEST_F(ZooEncounterPlacement, ANetFenceInAnAviaryGapIsNeverRefused)
{
    buildPark(kNetId, true);
    EXPECT_EQ(queryWall(kNetId, kPathGap, kTowardPath).error, GameActions::Status::ok);
}

// D-3315: with rides hidden, the encounters group files under the water bit and reads "Care & enrichment"; every
// other scenery group stays under "Habitats & scenery".
class ZooEncounterResearch : public ZooEncounterPlacement
{
protected:
    ResearchItem groupItem(std::string_view groupId)
    {
        const auto index = context->GetObjectManager().GetLoadedObjectEntryIndex(groupId);
        return ResearchItem(Research::EntryType::scenery, index, 0, ResearchCategory::sceneryGroup, 0);
    }

    // Runs research from the start of a new item until one is chosen; returns it.
    std::optional<ResearchItem> nextDesign(const std::vector<ResearchItem>& uninvented, uint8_t priorities)
    {
        auto& gs = gameState();
        gs.researchItemsUninvented = uninvented;
        gs.researchPriorities = priorities;
        gs.researchFundingLevel = RESEARCH_FUNDING_MAXIMUM;
        gs.researchProgressStage = RESEARCH_STAGE_INITIAL_RESEARCH;
        gs.researchProgress = 0;
        gs.researchNextItem = std::nullopt;
        for (int32_t i = 1; i <= 20000 && !gs.researchNextItem.has_value(); i++)
        {
            gs.currentTicks = static_cast<uint32_t>(i) * 32;
            ResearchUpdate();
        }
        return gs.researchNextItem;
    }
};

TEST_F(ZooEncounterResearch, TheEncountersGroupReadsAsCareAndEnrichment)
{
    buildPark();
    const auto item = groupItem(kEncountersGroupId);
    EXPECT_EQ(item.category, ResearchCategory::sceneryGroup) << "the saved category is never rewritten";
    EXPECT_EQ(Sim::EffectiveResearchCategory(gameState(), item), ResearchCategory::water);
    EXPECT_EQ(item.getCategoryName(), STR_ZOO_RESEARCH_CARE);
    EXPECT_EQ(item.getCategoryInventionString(), STR_ZOO_RESEARCH_CARE);
    EXPECT_EQ(Sim::ResearchCategoryLabel(gameState(), ResearchCategory::water), STR_ZOO_RESEARCH_CARE);
}

TEST_F(ZooEncounterResearch, OtherSceneryGroupsStayUnderHabitats)
{
    buildPark();
    const auto item = groupItem(kCareGroupId);
    EXPECT_EQ(Sim::EffectiveResearchCategory(gameState(), item), ResearchCategory::sceneryGroup);
    EXPECT_EQ(item.getCategoryName(), STR_ZOO_RESEARCH_HABITATS);
}

TEST_F(ZooEncounterResearch, TheResearchWindowListsACareRowBeforeAnimals)
{
    using RC = ResearchCategory;
    buildPark();
    EXPECT_EQ(
        Sim::ResearchPriorityRows(gameState(), true),
        (std::vector<RC>{ RC::transport, RC::gentle, RC::shop, RC::sceneryGroup, RC::water, RC::module }));
}

TEST_F(ZooEncounterResearch, ThereIsNoCareRowWhenTheParkHasNoEncountersGroupToResearch)
{
    using RC = ResearchCategory;
    buildPark();
    gameState().researchItemsUninvented.clear();
    gameState().researchItemsInvented.clear();
    EXPECT_EQ(Sim::ModuleResearchCategoryLabel(gameState(), RC::water), kStringIdNone);
    EXPECT_EQ(
        Sim::ResearchPriorityRows(gameState(), true),
        (std::vector<RC>{ RC::transport, RC::gentle, RC::shop, RC::sceneryGroup, RC::module }));
}

TEST_F(ZooEncounterResearch, ARidesParkKeepsTheGroupUnderHabitatsAndTheWaterRowIsRides)
{
    buildPark();
    GetZooState(gameState()).features.ridesEnabled = true;
    const auto item = groupItem(kEncountersGroupId);
    EXPECT_EQ(Sim::EffectiveResearchCategory(gameState(), item), ResearchCategory::sceneryGroup);
    EXPECT_NE(Sim::ResearchCategoryLabel(gameState(), ResearchCategory::water), STR_ZOO_RESEARCH_CARE);
}

TEST_F(ZooEncounterResearch, PrioritisingCareResearchesTheEncountersGroup)
{
    buildPark();
    const auto encounters = groupItem(kEncountersGroupId);
    const auto habitats = groupItem(kCareGroupId);
    const auto next = nextDesign({ habitats, encounters }, EnumToFlag(ResearchCategory::water));
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->entryIndex, encounters.entryIndex) << "the habitats group leads the list but is not prioritised";
}
