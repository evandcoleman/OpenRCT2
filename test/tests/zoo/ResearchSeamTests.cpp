/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The core research seam (D-1704) with a fake provider: no zoo code involved.

#include "ZooTestFixture.h"

#include <algorithm>
#include <iterator>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Research.h>
#include <openrct2/sim/ResearchProvider.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/zoo/MinimalPark.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr ObjectEntryIndex kKnownObjects = 3;
    constexpr auto kUnclaimedType = static_cast<Research::EntryType>(3);

    ResearchItem ModuleItem(ObjectEntryIndex index, Research::EntryType type = Research::EntryType::animal)
    {
        return ResearchItem(type, index, 0, ResearchCategory::module, 0);
    }

    class FakeResearch final : public Sim::IResearchEntryProvider
    {
    public:
        Research::EntryType type{ Research::EntryType::animal };
        ResearchCategory itemCategory{ ResearchCategory::module };
        mutable std::vector<ObjectEntryIndex> invented;

        Research::EntryType entryType() const override
        {
            return type;
        }
        ObjectType objectType() const override
        {
            return ObjectType::animal;
        }
        ResearchCategory category() const override
        {
            return itemCategory;
        }
        bool exists(ObjectEntryIndex index) const override
        {
            return index < kKnownObjects;
        }
        bool isInvented(const GameState_t& gameState, ObjectEntryIndex index) const override
        {
            const auto& pending = gameState.researchItemsUninvented;
            return std::none_of(pending.begin(), pending.end(), [&](const ResearchItem& item) {
                return item.type == type && item.entryIndex == index;
            });
        }
        StringId name(const ResearchItem&) const override
        {
            return STR_RESEARCH_CATEGORY_GENTLE;
        }
        StringId categoryName() const override
        {
            return STR_RESEARCH_CATEGORY_WATER;
        }
        StringId inventionString() const override
        {
            return STR_RESEARCH_NEW_WATER_RIDES;
        }
        void onInvented(GameState_t&, const ResearchItem& item) const override
        {
            invented.push_back(item.entryIndex);
        }
    };

    class FakeResearchModule final : public Sim::ISimModule
    {
    public:
        explicit FakeResearchModule(FakeResearch& research)
            : _research(research)
        {
        }
        std::string_view id() const override
        {
            return "fake-research";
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
        void registerResearch(Sim::ResearchRegistry& research) override
        {
            ASSERT_TRUE(research.add(_research));
        }

    private:
        FakeResearch& _research;
    };
} // namespace

TEST(ZooSeamResearchRegistry, RefusesCoreTypesClashesAndOtherCategories)
{
    Sim::ResearchRegistry registry;
    FakeResearch ride;
    ride.type = Research::EntryType::ride;
    EXPECT_FALSE(registry.add(ride));
    FakeResearch scenery;
    scenery.type = Research::EntryType::scenery;
    EXPECT_FALSE(registry.add(scenery));
    FakeResearch wrongCategory;
    wrongCategory.itemCategory = ResearchCategory::sceneryGroup;
    EXPECT_FALSE(registry.add(wrongCategory));
    EXPECT_TRUE(registry.empty());

    FakeResearch fine;
    EXPECT_TRUE(registry.add(fine));
    EXPECT_EQ(registry.forEntryType(Research::EntryType::animal), &fine);
    EXPECT_EQ(registry.forObjectType(ObjectType::animal), &fine);
    FakeResearch again;
    EXPECT_FALSE(registry.add(again)) << "one provider per entry type and object type";
}

class ZooSeamResearch : public ZooTestFixture
{
protected:
    FakeResearch fake;

    void SetUp() override
    {
        ZooTestFixture::SetUp();
        context.reset();
        auto modules = std::make_unique<Sim::SimModuleRegistry>();
        modules->add(std::make_unique<FakeResearchModule>(fake));
        context = CreateContext(
            CreatePlatformEnvironment(), Audio::CreateDummyAudioContext(), Ui::CreateDummyUiContext(), std::move(modules));
        ASSERT_TRUE(context->Initialise());
        const auto park = Zoo::CreateMinimalPark(*context, gameState(), {});
        ASSERT_TRUE(park.success) << park.error;
        ResearchResetItems(gameState());
        gameState().researchProgressStage = RESEARCH_STAGE_INITIAL_RESEARCH;
        gameState().researchNextItem = std::nullopt;
        gameState().researchLastItem = std::nullopt;
    }

    // One research step that finishes the current design.
    void finishDesign(const ResearchItem& item)
    {
        auto& gs = gameState();
        gs.researchNextItem = item;
        gs.researchProgressStage = RESEARCH_STAGE_COMPLETING_DESIGN;
        gs.researchProgress = 0xFFFF;
        gs.researchFundingLevel = RESEARCH_FUNDING_MAXIMUM;
        gs.currentTicks = 32;
        ResearchUpdate();
    }
};

TEST_F(ZooSeamResearch, InventionGoesToTheProvider)
{
    gameState().researchItemsUninvented = { ModuleItem(1), ModuleItem(2) };
    EXPECT_FALSE(ResearchIsInvented(ObjectType::animal, 1));

    finishDesign(ModuleItem(1));

    EXPECT_EQ(fake.invented, std::vector<ObjectEntryIndex>{ 1 });
    EXPECT_TRUE(ResearchIsInvented(ObjectType::animal, 1));
    EXPECT_FALSE(ResearchIsInvented(ObjectType::animal, 2));
    ASSERT_TRUE(gameState().researchLastItem.has_value());
    EXPECT_EQ(gameState().researchLastItem->entryIndex, 1);
    EXPECT_EQ(gameState().researchItemsInvented.size(), 1u);
}

TEST_F(ZooSeamResearch, FixDropsItemsWithoutProviderOrObject)
{
    auto wrongCategory = ModuleItem(2);
    wrongCategory.category = ResearchCategory::sceneryGroup;
    gameState().researchItemsUninvented = { ModuleItem(1), ModuleItem(7), ModuleItem(0, kUnclaimedType), wrongCategory };
    gameState().researchItemsInvented = { ModuleItem(0), ModuleItem(9) };

    ResearchFix();

    const auto moduleItems = [](const std::vector<ResearchItem>& items) {
        std::vector<ResearchItem> out;
        std::copy_if(items.begin(), items.end(), std::back_inserter(out), [](const ResearchItem& item) {
            return item.type != Research::EntryType::ride && item.type != Research::EntryType::scenery;
        });
        return out;
    };
    const auto uninvented = moduleItems(gameState().researchItemsUninvented);
    const auto invented = moduleItems(gameState().researchItemsInvented);
    ASSERT_EQ(uninvented.size(), 2u);
    EXPECT_EQ(uninvented[0].entryIndex, 1);
    EXPECT_EQ(uninvented[1].entryIndex, 2);
    EXPECT_EQ(uninvented[1].category, ResearchCategory::module) << "the provider's category is forced";
    ASSERT_EQ(invented.size(), 1u);
    EXPECT_EQ(invented[0].entryIndex, 0);
}

TEST_F(ZooSeamResearch, FixRestartsAnUnsupportedCurrentDesign)
{
    gameState().researchNextItem = ModuleItem(0, kUnclaimedType);
    gameState().researchLastItem = ModuleItem(8);
    gameState().researchProgressStage = RESEARCH_STAGE_DESIGNING;
    gameState().researchProgress = 1234;

    ResearchFix();

    EXPECT_FALSE(gameState().researchNextItem.has_value());
    EXPECT_FALSE(gameState().researchLastItem.has_value());
    EXPECT_EQ(gameState().researchProgressStage, RESEARCH_STAGE_INITIAL_RESEARCH);
    EXPECT_EQ(gameState().researchProgress, 0);
}

TEST_F(ZooSeamResearch, ProviderNamesItsItems)
{
    const auto item = ModuleItem(1);
    EXPECT_EQ(item.getName(), STR_RESEARCH_CATEGORY_GENTLE);
    EXPECT_EQ(item.getCategoryName(), STR_RESEARCH_CATEGORY_WATER);
    EXPECT_EQ(item.getCategoryInventionString(), STR_RESEARCH_NEW_WATER_RIDES);
    EXPECT_EQ(ResearchItemObjectType(item), ObjectType::animal);
    const auto unclaimed = ModuleItem(1, kUnclaimedType);
    EXPECT_EQ(unclaimed.getName(), kStringIdEmpty);
    EXPECT_EQ(ResearchItemObjectType(unclaimed), ObjectType::none);
}

TEST_F(ZooSeamResearch, ModuleItemsAreResearchedInPriorityOrder)
{
    gameState().researchItemsUninvented = { ModuleItem(1) };
    gameState().researchPriorities = EnumToFlag(ResearchCategory::module);
    gameState().researchFundingLevel = RESEARCH_FUNDING_MAXIMUM;
    gameState().researchProgressStage = RESEARCH_STAGE_INITIAL_RESEARCH;
    gameState().researchProgress = 0xFFFF;
    gameState().currentTicks = 32;
    ResearchUpdate();
    ASSERT_TRUE(gameState().researchNextItem.has_value());
    EXPECT_EQ(gameState().researchNextItem->type, Research::EntryType::animal);
    EXPECT_EQ(gameState().researchProgressStage, RESEARCH_STAGE_DESIGNING);
}
