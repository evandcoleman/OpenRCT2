/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../TestData.h"
#include "ZooAnimalFixture.h"

#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/guest/EnclosureAttractionProvider.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <optional>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // Capybara appeal (data/zoo/objects/zoo.animal.capybara).
    constexpr uint32_t kCapybaraAppeal = 40;
    // CalculateParkRating: no rides costs 200; one ride at 100 % uptime gives it back.
    constexpr int32_t kOneRideAtFullUptime = 200;
    constexpr uint32_t kDays = 30;
    // B-301: with no attractions a park draws about 0.4 guests a day. M4 seeds 1-4 gave 43-53 guests with
    // three capybaras and 2-9 without. Since M5 the plain pen (a trough, no foliage, no pond) scores about 140
    // of 255 on the capybara's habitat, so seed 1 gives 30 with animals and 3 without: 20 still separates them.
    constexpr uint32_t kMeaningfulGuestsAfter30Days = 20;
} // namespace

class ZooAttractions : public ZooAnimalFixture
{
protected:
    Sim::AttractionContribution contribution()
    {
        return context->GetSimModules().attractionContribution(gameState());
    }

    // PLAN 7 step 13 shape: spawn path -> entrance -> stub -> 9x9 path loop whose whole
    // interior (9..15, 13..19) is one fenced enclosure, so every inner loop tile is a view edge.
    void buildZooPark(uint32_t animals)
    {
        auto result = ScriptedParkBuilder(gameState(), *context)
                          .map(32, 32)
                          .flatLand(14)
                          .ownAll()
                          .unown({ 1, 16 }, { 2, 16 })
                          .parkEntrance({ 3, 16 }, 2)
                          .pathLine({ 1, 16 }, { 2, 16 })
                          .peepSpawn({ 1, 16 }, 0)
                          .pathLine({ 4, 16 }, { 8, 16 })
                          .pathLine({ 8, 12 }, { 16, 12 })
                          .pathLine({ 16, 12 }, { 16, 20 })
                          .pathLine({ 16, 20 }, { 8, 20 })
                          .pathLine({ 8, 20 }, { 8, 12 })
                          .fenceRect({ 9, 13 }, { 15, 19 })
                          // Since M4 a pen without water is a neglected one, and M5's habitat need pulls a
                          // neglected pen's welfare lower still; a trough keeps this about attraction, not care.
                          .scenery({ 15, 19 }, kTroughObject)
                          // Free entry: with one appeal-40 pen worth £4-8 of value for money, any fee above
                          // that hits the upstream overpricing penalty (see B-301 note), which is pricing,
                          // not the attraction gap this test covers.
                          .entranceFee(0)
                          .openPark()
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
        for (uint32_t i = 0; i < animals; i++)
        {
            AnimalPlaceAction place(TileCoordsXY{ 11 + static_cast<int32_t>(i), 16 }.toCoordsXY(), capybara);
            gInUpdateCode = true;
            const auto placed = GameActions::Execute(&place, gameState());
            gInUpdateCode = false;
            ASSERT_EQ(placed.error, GameActions::Status::ok) << placed.getErrorMessage();
        }
        seed();
    }

    uint32_t guestsAfter(uint32_t days)
    {
        tickDays(days);
        return gameState().park.numGuestsInPark;
    }
};

TEST_F(ZooAttractions, NoAnimalsContributeNothing)
{
    buildPark();
    ASSERT_FALSE(encloseAround({ 5, 5 }).IsNull());
    EXPECT_EQ(contribution(), Sim::AttractionContribution{});
}

TEST_F(ZooAttractions, OccupiedEnclosureCountsOnceValuedByAppealAndWelfare)
{
    buildPark();
    const auto home = encloseAround({ 5, 5 });
    ASSERT_NE(spawnAnimal({ 5, 5 }, home), nullptr);
    auto* hungry = spawnAnimal({ 6, 6 }, home);
    ASSERT_NE(hungry, nullptr);
    hungry->welfare = 0;

    // Mean appeal 40 x mean welfare 127.5 / 255 = 20, in exact integer maths over the sums:
    // appealSum 80 x welfareSum 255 / (2 x 2 x 255).
    constexpr uint32_t kValue = 20;
    static_assert(kCapybaraAppeal * 2 * Animal::kMaxNeed / (2 * 2 * Animal::kMaxNeed) == kValue);
    const auto expected = Sim::AttractionContribution{ 1, kValue, kValue * kValueForMoneyPerPoint };
    EXPECT_EQ(contribution(), expected);
}

TEST_F(ZooAttractions, ParkRatingCountsOccupiedEnclosureLikeARide)
{
    buildPark();
    const auto home = encloseAround({ 5, 5 });
    const auto without = Park::CalculateParkRating(gameState().park, gameState());
    ASSERT_NE(spawnAnimal({ 5, 5 }, home), nullptr);
    const auto with = Park::CalculateParkRating(gameState().park, gameState());

    EXPECT_EQ(with - without, kOneRideAtFullUptime);
}

TEST_F(ZooAttractions, ZooDrawsGuestsWithoutRides)
{
    buildZooPark(3);
    const auto guests = guestsAfter(kDays);
    RecordProperty("guestsAfter30Days", static_cast<int>(guests));
    EXPECT_GE(guests, kMeaningfulGuestsAfter30Days);
}

TEST_F(ZooAttractions, RideLessParkWithoutAnimalsStaysNearlyEmpty)
{
    buildZooPark(0);
    const auto guests = guestsAfter(kDays);
    RecordProperty("guestsAfter30Days", static_cast<int>(guests));
    EXPECT_LT(guests, kMeaningfulGuestsAfter30Days);
}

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
} // namespace

class ZooUpstreamParity : public ZooTestFixture
{
protected:
    // An upstream park with rides and guests, run for a while: what the rating code sees.
    // nullopt when the fixture can't load (TestData paths are relative: run from build/).
    std::optional<UpstreamOutcome> runEverythingPark()
    {
        const auto path = TestData::GetParkPath("EverythingPark.park");
        if (!context->LoadParkFromFile(path))
            return std::nullopt;
        seed();
        tick(2048);
        auto& park = gameState().park;
        return UpstreamOutcome{ Park::CalculateParkRating(park, gameState()), park.suggestedGuestMaximum, park.rating,
                                gameState().entities.getAllEntitiesChecksum().toString() };
    }
};

// A park without zoo content must rate, size and simulate exactly as upstream (no modules at all).
TEST_F(ZooUpstreamParity, ParkWithoutZooStateMatchesUpstream)
{
    const auto withZooModule = runEverythingPark();
    ASSERT_TRUE(withZooModule.has_value()) << "could not load EverythingPark.park";
    EXPECT_TRUE(GetZooState(gameState()).enclosures.all().empty());
    EXPECT_GT(withZooModule->suggestedGuestMaximum, 0u);

    context.reset();
    context = CreateContext(
        CreatePlatformEnvironment(), Audio::CreateDummyAudioContext(), Ui::CreateDummyUiContext(),
        std::make_unique<Sim::SimModuleRegistry>());
    ASSERT_TRUE(context->Initialise());
    ASSERT_EQ(context->GetSimModules().size(), 0u);
    const auto upstream = runEverythingPark();
    ASSERT_TRUE(upstream.has_value()) << "could not load EverythingPark.park";

    EXPECT_EQ(*withZooModule, *upstream);
}
