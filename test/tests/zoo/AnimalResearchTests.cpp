/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Species as research items, and placement gated on them (D-1704, D-1705).

#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <string_view>
#include <variant>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kCapybara = "zoo.animal.capybara";
    constexpr std::string_view kMeerkat = "zoo.animal.meerkat";
    // One stage of research at maximum funding: 400 progress per update, every 32 ticks, past 0xFFFF.
    constexpr uint32_t kUpdatesPerStage = 164;
    constexpr uint32_t kTicksPerUpdate = 32;
    // Initial research, designing, completing design.
    constexpr uint32_t kTicksToInvent = 3 * kUpdatesPerStage * kTicksPerUpdate;
} // namespace

class ZooResearch : public ZooTestFixture
{
protected:
    // A 16x16 park with one fenced pen (4..7, 4..7); capybara researched, meerkat waiting.
    void buildPark(bool withResearch = true)
    {
        seed();
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll().fenceRect({ 4, 4 }, { 7, 7 });
        if (withResearch)
        {
            const std::array invented{ kCapybara };
            const std::array uninvented{ kMeerkat };
            builder.researchAnimals(invented, uninvented).researchFunding(RESEARCH_FUNDING_MAXIMUM);
        }
        const auto result = builder.openPark().finish();
        ASSERT_TRUE(result.success) << result.error;
        gameState().researchProgressStage = RESEARCH_STAGE_INITIAL_RESEARCH;
        gameState().researchProgress = 0;
        seed();
    }

    ObjectEntryIndex species(std::string_view id)
    {
        return context->GetObjectManager().GetLoadedObjectEntryIndex(id);
    }

    GameActions::Result place(std::string_view id, const TileCoordsXY& tile = { 5, 5 })
    {
        AnimalPlaceAction action(tile.toCoordsXY(), species(id));
        gInUpdateCode = true;
        auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        return result;
    }

    MemoryStream save()
    {
        MemoryStream ms;
        ParkFileExporter exporter;
        exporter.Export(gameState(), ms, kParkFileNetCompressionLevel);
        ms.SetPosition(0);
        return ms;
    }

    // Ticks until the species leaves the uninvented list; the ticks run, or 0 past `limit`.
    uint32_t ticksUntilResearched(ObjectEntryIndex index, uint32_t limit)
    {
        for (uint32_t ticks = 1; ticks <= limit; ticks++)
        {
            gameStateUpdateLogic();
            if (IsSpeciesResearched(gameState(), index))
                return ticks;
        }
        return 0;
    }
};

TEST_F(ZooResearch, UninventedSpeciesIsRefusedUntilResearched)
{
    buildPark();
    EXPECT_TRUE(IsSpeciesResearched(gameState(), species(kCapybara)));
    EXPECT_FALSE(IsSpeciesResearched(gameState(), species(kMeerkat)));
    EXPECT_FALSE(ResearchIsInvented(ObjectType::animal, species(kMeerkat)));

    EXPECT_EQ(place(kCapybara).error, GameActions::Status::ok);
    const auto refused = place(kMeerkat);
    EXPECT_EQ(refused.error, GameActions::Status::disallowed);
    EXPECT_EQ(std::get<StringId>(refused.errorMessage), STR_ZOO_SPECIES_NOT_RESEARCHED);

    ASSERT_NE(ticksUntilResearched(species(kMeerkat), 2 * kTicksToInvent), 0u);
    EXPECT_EQ(place(kMeerkat).error, GameActions::Status::ok);
    ASSERT_TRUE(gameState().researchLastItem.has_value());
    EXPECT_EQ(gameState().researchLastItem->type, Research::EntryType::animal);
}

TEST_F(ZooResearch, CheatAndEditorPlaceUninventedSpecies)
{
    buildPark();
    gameState().cheats.ignoreResearchStatus = true;
    EXPECT_EQ(place(kMeerkat).error, GameActions::Status::ok);
    gameState().cheats.ignoreResearchStatus = false;

    // The scripted builder runs in the editor scene: inherited zoos may hold any species.
    ScriptedParkBuilder builder(gameState(), *context);
    const std::array none = std::array<std::string_view, 0>{};
    const std::array uninvented{ kMeerkat };
    const auto result = builder.map(16, 16)
                            .flatLand(14)
                            .ownAll()
                            .fenceRect({ 4, 4 }, { 7, 7 })
                            .researchAnimals(none, uninvented)
                            .animal({ 5, 5 }, kMeerkat)
                            .finish();
    EXPECT_TRUE(result.success) << result.error;
}

// At maximum funding a species takes three research stages; scenario pacing depends on it.
TEST_F(ZooResearch, MaximumFundingInventsASpeciesInThreeStages)
{
    buildPark();
    const auto ticks = ticksUntilResearched(species(kMeerkat), 2 * kTicksToInvent);
    RecordProperty("ticksToInvent", static_cast<int>(ticks));
    EXPECT_GE(ticks, kTicksToInvent - kTicksPerUpdate);
    EXPECT_LE(ticks, kTicksToInvent + kTicksPerUpdate);
}

// D-1704: a park saved before research knew animals (no animal items) offers every species.
TEST_F(ZooResearch, ParkWithoutAnimalResearchOffersEverySpecies)
{
    buildPark(false);
    auto ms = save();
    auto* bytes = static_cast<uint8_t*>(const_cast<void*>(ms.GetData()));
    const uint32_t v65 = 65;
    const uint32_t v64 = 64;
    std::memcpy(bytes + 4, &v65, sizeof(v65)); // header: magic, target version, min version
    std::memcpy(bytes + 8, &v64, sizeof(v64));
    ASSERT_TRUE(context->LoadParkFromStream(&ms, ""));

    for (auto id : ScriptedParkBuilder::kSpeciesObjects)
    {
        const auto index = species(id);
        ASSERT_NE(index, kObjectEntryIndexNull) << id;
        EXPECT_TRUE(IsSpeciesAvailable(gameState(), index)) << id;
    }
    EXPECT_EQ(place(kMeerkat).error, GameActions::Status::ok);
}

TEST_F(ZooResearch, ResearchProgressSurvivesSaveAndLoad)
{
    buildPark();
    tick(kTicksToInvent / 2); // into the design stage
    ASSERT_EQ(gameState().researchProgressStage, RESEARCH_STAGE_DESIGNING);
    const auto stage = gameState().researchProgressStage;
    const auto progress = gameState().researchProgress;
    const auto next = gameState().researchNextItem;

    auto ms = save();
    ASSERT_TRUE(context->LoadParkFromStream(&ms, ""));

    EXPECT_EQ(gameState().researchProgressStage, stage);
    EXPECT_EQ(gameState().researchProgress, progress);
    ASSERT_TRUE(gameState().researchNextItem.has_value());
    EXPECT_EQ(*gameState().researchNextItem, *next);
    EXPECT_FALSE(IsSpeciesResearched(gameState(), species(kMeerkat)));
    EXPECT_TRUE(IsSpeciesResearched(gameState(), species(kCapybara)));
    EXPECT_NE(ticksUntilResearched(species(kMeerkat), kTicksToInvent), 0u) << "research continues after the load";
}

TEST_F(ZooResearch, ItemsAreNamedAfterTheSpecies)
{
    buildPark();
    const auto item = AnimalResearchItem(species(kMeerkat));
    const auto* meerkat = context->GetObjectManager().GetLoadedObject<AnimalObject>(species(kMeerkat));
    ASSERT_NE(meerkat, nullptr);
    EXPECT_NE(meerkat->getNameStringId(), kStringIdNone);
    EXPECT_EQ(item.getName(), meerkat->getNameStringId());
    EXPECT_EQ(item.getCategoryName(), STR_ZOO_RESEARCH_CATEGORY_ANIMALS);
    EXPECT_EQ(item.getCategoryInventionString(), STR_ZOO_RESEARCH_NEW_ANIMALS);
}

// M12 (D-2209): a scenario can leave species out altogether: unloaded, they are neither offered, researched nor saved.
TEST_F(ZooResearch, UnloadedSpeciesLeaveThePark)
{
    seed();
    ScriptedParkBuilder builder(gameState(), *context);
    const std::array invented{ kCapybara };
    const std::array uninvented{ kMeerkat };
    const std::array absent{ kMeerkat };
    const auto result = builder.map(16, 16)
                            .flatLand(14)
                            .ownAll()
                            .researchAnimals(invented, uninvented)
                            .unloadSpecies(absent)
                            .openPark()
                            .finish();
    ASSERT_TRUE(result.success) << result.error;

    const auto animalItems = [](const auto& items) {
        return std::count_if(items.begin(), items.end(), [](const ResearchItem& item) {
            return item.type == Research::EntryType::animal;
        });
    };
    EXPECT_EQ(species(kMeerkat), kObjectEntryIndexNull);
    EXPECT_EQ(animalItems(gameState().researchItemsUninvented), 0);
    EXPECT_EQ(animalItems(gameState().researchItemsInvented), 1);

    auto ms = save();
    ASSERT_TRUE(context->LoadParkFromStream(&ms, ""));
    EXPECT_EQ(species(kMeerkat), kObjectEntryIndexNull);
    ASSERT_NE(species(kCapybara), kObjectEntryIndexNull);
    EXPECT_TRUE(IsSpeciesResearched(gameState(), species(kCapybara)));
}

TEST_F(ZooResearch, ASpeciesWithAnimalsInTheParkCannotBeUnloaded)
{
    seed();
    ScriptedParkBuilder builder(gameState(), *context);
    const std::array absent{ kCapybara };
    const auto result = builder.map(16, 16)
                            .flatLand(14)
                            .ownAll()
                            .fenceRect({ 4, 4 }, { 7, 7 })
                            .animal({ 5, 5 }, kCapybara)
                            .unloadSpecies(absent)
                            .finish();
    EXPECT_FALSE(result.success);
    EXPECT_NE(species(kCapybara), kObjectEntryIndexNull);
}
