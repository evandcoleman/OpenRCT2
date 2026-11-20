/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-1713, D-1715(1), D-1808: species research in the scenario editor. Deselecting a species removes its item;
// re-populating research keeps the editor's uninvented species and adds new species as invented, without RNG.

#include "ZooTestFixture.h"

#include <algorithm>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/management/Research.h>
#include <openrct2/object/Object.h>
#include <openrct2/object/ObjectList.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/scenes/editor/EditorController.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <string_view>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooEditorResearch : public ZooTestFixture
{
protected:
    static constexpr std::string_view kFlamingo = "zoo.animal.flamingo";
    static constexpr std::string_view kZebra = "zoo.animal.zebra";

    // A builder park (every species loaded) with capybaras invented and flamingos waiting for research.
    void buildPark()
    {
        seed();
        const std::string_view invented[] = { ScriptedParkBuilder::kDefaultSpecies };
        const std::string_view uninvented[] = { kFlamingo };
        auto result = ScriptedParkBuilder(gameState(), *context)
                          .map(16, 16)
                          .flatLand(14)
                          .researchAnimals(invented, uninvented)
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    ObjectEntryIndex indexOf(std::string_view id)
    {
        return context->GetObjectManager().GetLoadedObjectEntryIndex(id);
    }

    // What the object selection window does when it closes after `deselected` were unticked.
    void deselectAndClose(std::initializer_list<std::string_view> deselected)
    {
        Editor::Sub6AB211();
        auto& objectManager = context->GetObjectManager();
        const auto* items = ObjectRepositoryGetItems();
        for (size_t i = 0; i < ObjectRepositoryGetItemsCount(); i++)
        {
            const bool loaded = objectManager.GetLoadedObject(ObjectEntryDescriptor(items[i])) != nullptr;
            const bool dropped = std::find(deselected.begin(), deselected.end(), items[i].Identifier) != deselected.end();
            Editor::_objectSelectionFlags[i] = {};
            if (loaded && !dropped)
                Editor::_objectSelectionFlags[i].set(ObjectSelectionFlag::selected);
        }
        Editor::UnloadUnselectedObjects();
    }

    std::vector<ObjectEntryIndex> animalItems(const std::vector<ResearchItem>& list) const
    {
        std::vector<ObjectEntryIndex> out;
        for (const auto& item : list)
        {
            if (item.type == Research::EntryType::animal)
                out.push_back(item.entryIndex);
        }
        std::sort(out.begin(), out.end());
        return out;
    }
};

TEST_F(ZooEditorResearch, DeselectingSpeciesRemovesItsItem)
{
    buildPark();
    const auto capybara = indexOf(ScriptedParkBuilder::kDefaultSpecies);
    ASSERT_EQ(animalItems(gameState().researchItemsUninvented), std::vector<ObjectEntryIndex>{ indexOf(kFlamingo) });

    deselectAndClose({ kFlamingo });

    EXPECT_EQ(indexOf(kFlamingo), kObjectEntryIndexNull) << "the flamingo object is unloaded";
    EXPECT_TRUE(animalItems(gameState().researchItemsUninvented).empty());
    EXPECT_EQ(animalItems(gameState().researchItemsInvented), std::vector<ObjectEntryIndex>{ capybara });
}

// A freed slot is reused by the next species loaded; a stale item there would name the wrong species.
TEST_F(ZooEditorResearch, SlotReuseDoesNotRelabel)
{
    buildPark();
    const auto flamingoSlot = indexOf(kFlamingo);
    deselectAndClose({ kFlamingo, kZebra });

    ASSERT_NE(context->GetObjectManager().LoadObject(kZebra), nullptr);
    ASSERT_EQ(indexOf(kZebra), flamingoSlot) << "the zebra should take the first free slot";
    EXPECT_TRUE(animalItems(gameState().researchItemsUninvented).empty()) << "no item now names the zebra";
}

// Closing object selection in the editor re-populates research. Upstream wiped every species item there.
TEST_F(ZooEditorResearch, PopulateKeepsUninventedSpecies)
{
    buildPark();
    gameState().researchPriorities = 0;
    ResearchPopulateListRandom();

    EXPECT_EQ(animalItems(gameState().researchItemsUninvented), std::vector<ObjectEntryIndex>{ indexOf(kFlamingo) });
    std::vector<ObjectEntryIndex> others;
    for (auto id : ScriptedParkBuilder::kEverySpeciesObject)
    {
        if (id != kFlamingo)
            others.push_back(indexOf(id));
    }
    std::sort(others.begin(), others.end());
    EXPECT_EQ(animalItems(gameState().researchItemsInvented), others);
    EXPECT_NE(gameState().researchPriorities & EnumToFlag(ResearchCategory::module), 0);
}

TEST_F(ZooEditorResearch, NewSpeciesStartInvented)
{
    seed();
    auto result = ScriptedParkBuilder(gameState(), *context).map(16, 16).flatLand(14).finish();
    ASSERT_TRUE(result.success) << result.error;
    ASSERT_TRUE(animalItems(gameState().researchItemsInvented).empty());

    const auto rngBefore = ScenarioRandState();
    ResearchPopulateListRandom();

    EXPECT_EQ(animalItems(gameState().researchItemsInvented).size(), ScriptedParkBuilder::kEverySpeciesObject.size());
    EXPECT_TRUE(animalItems(gameState().researchItemsUninvented).empty());
    for (const auto& item : gameState().researchItemsInvented)
    {
        if (item.type == Research::EntryType::animal)
            EXPECT_EQ(item.category, ResearchCategory::module);
    }
    // Upstream draws once per ride object and once per scenery group; species add no draws.
    const auto rngAfter = ScenarioRandState();
    ScenarioRandSeed(rngBefore.s0, rngBefore.s1);
    auto& objectManager = context->GetObjectManager();
    for (auto type : { ObjectType::ride, ObjectType::sceneryGroup })
    {
        for (size_t i = 0; i < getObjectTypeLimit(type); i++)
        {
            if (objectManager.GetLoadedObject(type, i) != nullptr)
                (void)ScenarioRand();
        }
    }
    EXPECT_EQ(ScenarioRandState().s0, rngAfter.s0);
    EXPECT_EQ(ScenarioRandState().s1, rngAfter.s1);
}
