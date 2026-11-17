/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The core award seam (D-1708) with a fake module: no zoo code involved.

#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/SpriteIds.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Award.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/sim/AwardProvider.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/MinimalPark.h>

#include <algorithm>
#include <array>
#include <set>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr auto kGood = static_cast<AwardType>(28);
    constexpr auto kBad = static_cast<AwardType>(29);
    constexpr auto kThird = static_cast<AwardType>(30);
    constexpr auto kUnregistered = static_cast<AwardType>(25);
    constexpr auto kOutOfRange = static_cast<AwardType>(40);
    constexpr ImageIndex kFakeIcon = SPR_AWARD_MOST_TIDY;

    class FakeAwards final : public Sim::IAwardProvider
    {
    public:
        std::vector<Sim::ModuleAwardDescriptor> list{
            { kGood, true, STR_AWARD_MOST_TIDY, STR_NEWS_ITEM_MOST_TIDY, kFakeIcon, "fakeGood" },
            { kBad, false, STR_AWARD_MOST_UNTIDY, STR_NEWS_ITEM_AWARD_MOST_UNTIDY, kFakeIcon, "fakeBad" },
            { kThird, true, STR_AWARD_SAFEST, STR_NEWS_ITEM_SAFEST, kFakeIcon, "fakeThird" },
        };
        std::set<AwardType> deservedNow{ kGood, kBad, kThird };
        mutable std::vector<AwardType> asked;

        std::span<const Sim::ModuleAwardDescriptor> descriptors() const override
        {
            return list;
        }

        bool deserved(AwardType id, const GameState_t&, const Park::ParkData&, AwardTypes) const override
        {
            asked.push_back(id);
            return deservedNow.contains(id);
        }
    };

    class FakeAwardModule final : public Sim::ISimModule
    {
    public:
        explicit FakeAwardModule(FakeAwards& awards)
            : _awards(awards)
        {
        }

        std::string_view id() const override
        {
            return "fake-awards";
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
        void registerAwards(Sim::AwardRegistry& awards) override
        {
            ASSERT_TRUE(awards.add(_awards));
        }

    private:
        FakeAwards& _awards;
    };

    bool HasAward(const GameState_t& gameState, AwardType type)
    {
        const auto& awards = gameState.park.currentAwards;
        return std::any_of(awards.begin(), awards.end(), [type](const Award& a) { return a.type == type; });
    }

    size_t CountModuleAwards(const GameState_t& gameState)
    {
        const auto& awards = gameState.park.currentAwards;
        return std::count_if(
            awards.begin(), awards.end(), [](const Award& a) { return EnumValue(a.type) >= Sim::kFirstModuleAward; });
    }
} // namespace

class ZooSeamAwards : public ZooTestFixture
{
protected:
    FakeAwards fakes;

    void SetUp() override
    {
        ZooTestFixture::SetUp();
        context.reset();
        auto modules = std::make_unique<Sim::SimModuleRegistry>();
        modules->add(std::make_unique<FakeAwardModule>(fakes));
        context = CreateContext(
            CreatePlatformEnvironment(), Audio::CreateDummyAudioContext(), Ui::CreateDummyUiContext(), std::move(modules));
        ASSERT_TRUE(context->Initialise());
        const auto park = Zoo::CreateMinimalPark(*context, gameState(), {});
        ASSERT_TRUE(park.success) << park.error;
        gameState().park.flags.set(ParkFlag::parkOpen);
        AwardReset();
        seed();
    }

    // An award update at the start of the given month.
    void updateAt(uint32_t monthsElapsed)
    {
        gameState().date.monthsElapsed = monthsElapsed;
        AwardUpdateAll();
    }
};

TEST(ZooSeamAwardRegistry, RefusesReservedOutOfRangeAndDuplicateIds)
{
    Sim::AwardRegistry registry;
    FakeAwards reserved;
    reserved.list = { { static_cast<AwardType>(Sim::kFirstModuleAward - 1), true, 0, 0, 0, "x" } };
    EXPECT_FALSE(registry.add(reserved));
    FakeAwards tooHigh;
    tooHigh.list = { { static_cast<AwardType>(Sim::kAwardTypeLimit), true, 0, 0, 0, "x" } };
    EXPECT_FALSE(registry.add(tooHigh));
    FakeAwards twice;
    twice.list = { { kGood, true, 0, 0, 0, "a" }, { kGood, true, 0, 0, 0, "b" } };
    EXPECT_FALSE(registry.add(twice));
    EXPECT_TRUE(registry.empty()) << "a refused provider adds nothing";

    FakeAwards fine;
    EXPECT_TRUE(registry.add(fine));
    EXPECT_EQ(registry.size(), 3u);
    FakeAwards again;
    again.list = { { kThird, true, 0, 0, 0, "c" } };
    EXPECT_FALSE(registry.add(again)) << "ids are unique across providers";
    EXPECT_EQ(registry.size(), 3u);
}

TEST(ZooSeamAwardRegistry, CandidateIsRoundRobinByMonth)
{
    Sim::AwardRegistry registry;
    EXPECT_FALSE(registry.candidateForMonth(0).has_value());
    FakeAwards fakes;
    ASSERT_TRUE(registry.add(fakes));
    const std::array expected{ kGood, kBad, kThird, kGood, kBad, kThird, kGood };
    for (uint32_t month = 0; month < expected.size(); month++)
        EXPECT_EQ(registry.candidateForMonth(month), expected[month]) << "month " << month;
}

TEST_F(ZooSeamAwards, OffersThisMonthsCandidateWhenDeserved)
{
    updateAt(0);
    EXPECT_TRUE(HasAward(gameState(), kGood));
    EXPECT_EQ(CountModuleAwards(gameState()), 1u) << "one module candidate per month";
    updateAt(1);
    EXPECT_TRUE(HasAward(gameState(), kBad));
    fakes.deservedNow.erase(kThird);
    updateAt(2);
    EXPECT_FALSE(HasAward(gameState(), kThird));
    EXPECT_EQ(CountModuleAwards(gameState()), 2u);
}

TEST_F(ZooSeamAwards, ActiveCandidateIsNotGrantedTwice)
{
    updateAt(0);
    ASSERT_TRUE(HasAward(gameState(), kGood));
    fakes.asked.clear();
    updateAt(3); // kGood again
    EXPECT_TRUE(fakes.asked.empty()) << "an active award is not even checked";
    EXPECT_EQ(CountModuleAwards(gameState()), 1u);
}

TEST_F(ZooSeamAwards, NothingWhenAllSlotsAreTaken)
{
    auto& awards = gameState().park.currentAwards;
    for (auto type : { AwardType::mostTidy, AwardType::bestValue, AwardType::safest, AwardType::bestStaff })
        awards.push_back(Award{ 5, type });
    updateAt(0);
    EXPECT_EQ(CountModuleAwards(gameState()), 0u);
    EXPECT_TRUE(fakes.asked.empty());
}

TEST_F(ZooSeamAwards, NothingWhileTheParkIsClosed)
{
    gameState().park.flags.unset(ParkFlag::parkOpen);
    updateAt(0);
    EXPECT_EQ(CountModuleAwards(gameState()), 0u);
}

TEST_F(ZooSeamAwards, DescriptorSuppliesTextNewsIconAndEffect)
{
    EXPECT_TRUE(AwardIsPositive(kGood));
    EXPECT_FALSE(AwardIsPositive(kBad));
    EXPECT_EQ(AwardGetText(kGood), STR_AWARD_MOST_TIDY);
    EXPECT_EQ(AwardGetNews(kBad), STR_NEWS_ITEM_AWARD_MOST_UNTIDY);
    EXPECT_EQ(AwardGetSprite(kThird), kFakeIcon);
    EXPECT_FALSE(AwardIsPositive(kUnregistered));
    EXPECT_EQ(AwardGetText(kUnregistered), kStringIdEmpty);
    // Upstream awards are untouched.
    EXPECT_TRUE(AwardIsPositive(AwardType::mostTidy));
    EXPECT_EQ(AwardGetText(AwardType::safest), STR_AWARD_SAFEST);
}

TEST_F(ZooSeamAwards, GuestGenerationFollowsTheDescriptorsEffect)
{
    auto probabilityWith = [this](std::vector<Award> awards) {
        auto& park = gameState().park;
        park.currentAwards = std::move(awards);
        gameState().currentTicks = 512;
        Park::Update(park, gameState());
        return park.guestGenerationProbability;
    };
    const auto none = probabilityWith({});
    const auto good = probabilityWith({ Award{ 5, kGood } });
    const auto bad = probabilityWith({ Award{ 5, kBad } });
    EXPECT_GT(good, none);
    EXPECT_LT(bad, none);
}

TEST_F(ZooSeamAwards, UnknownAwardsAreDroppedOnLoad)
{
    auto& awards = gameState().park.currentAwards;
    awards = { Award{ 5, kBad }, Award{ 4, kUnregistered }, Award{ 3, kOutOfRange }, Award{ 2, AwardType::mostTidy } };

    MemoryStream ms;
    ParkFileExporter exporter;
    exporter.Export(gameState(), ms, kParkFileNetCompressionLevel);
    ms.SetPosition(0);
    ASSERT_TRUE(context->LoadParkFromStream(&ms, ""));

    const auto& loaded = gameState().park.currentAwards;
    ASSERT_EQ(loaded.size(), 2u);
    EXPECT_EQ(loaded[0].type, kBad);
    EXPECT_EQ(loaded[0].time, 5u);
    EXPECT_EQ(loaded[1].type, AwardType::mostTidy);
}
