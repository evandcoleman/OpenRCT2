/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M18 step 9 (D-2806): a ride that passes a pen gains excitement from the view: the pen tiles within one tile of its
// track times what the animals are worth to watch, capped at +1.00. Computed in the rating pass; nothing is saved.

#include "ZooRideFixture.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideRatings.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/guest/EnclosureAttractionProvider.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/rides/RideViewBonus.h>

#include <array>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr std::string_view kZebra = "zoo.animal.zebra";
    constexpr std::string_view kSteelFence = "zoo.wall.fence_steel"; // holds zebras
    constexpr uint8_t kLandHeight = 14;
    constexpr int32_t kGroundZ = kLandHeight * kCoordsZStep;
    constexpr uint32_t kMaxTicksToRate = 12000;
    // The monorail loop's station side runs along y = 20 from x 6; a 6x6 pen sits beside it on the +y side, so its
    // first row (y = 21) is in view: 6 tiles.
    constexpr TileCoordsXY kStation{ 6, 20 };
    constexpr TileCoordsXY kBesideFrom{ 10, 21 };
    constexpr TileCoordsXY kBesideTo{ 15, 26 };
    constexpr std::array<TileCoordsXY, 3> kBesideZebras = { TileCoordsXY{ 11, 23 }, { 13, 24 }, { 14, 22 } };
} // namespace

class ZooRideViewBonus : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kMonorail) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
        seed();
    }

    SpeciesLookup speciesLookup()
    {
        return [this](ObjectEntryIndex index) {
            return context->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        };
    }

    const EnclosureRegistry& pens()
    {
        return GetZooState(gameState()).enclosures;
    }

    // A straight run along y = 10 over a 6x6 zebra pen (x, y 8..13), high enough to clear it.
    RideId buildRunOverPen(bool animals)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(24, 24).flatLand(kLandHeight).ownAll().fenceRect({ 8, 8 }, { 13, 13 }, kSteelFence).ride(kMonorail);
        for (int32_t x = 6; x <= 15; x++)
            builder.track(TrackElemType::flat, { x, 10 }, 2, kGroundZ + 48);
        if (animals)
            builder.animal({ 10, 12 }, kZebra).animal({ 12, 9 }, kZebra);
        auto result = builder.finish();
        EXPECT_TRUE(result.success) << result.error;
        tick(1);
        return result.rides.empty() ? RideId::GetNull() : result.rides.front();
    }

    // The monorail loop with the pen beside its station side; returns its excitement once rated.
    int32_t ratedLoopExcitement(bool animals)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(32, 32)
            .flatLand(kLandHeight)
            .ownAll()
            .fenceRect(kBesideFrom, kBesideTo, kSteelFence)
            .ride(kMonorail)
            .trackRun(MonorailLoopPieces(8, 4), kStation, kLoopDirection, kGroundZ)
            .rideEntrance(kStation + kOutside)
            .rideExit({ kStation.x + 2, kStation.y + kOutside.y })
            .openRide();
        if (animals)
            for (const auto& tile : kBesideZebras)
                builder.animal(tile, kZebra);
        auto result = builder.finish();
        EXPECT_TRUE(result.success) << result.error;
        if (!result.success || result.rides.empty())
            return -1;
        auto* ride = GetRide(result.rides.front());
        for (uint32_t t = 0; t < kMaxTicksToRate && (ride->ratings.isNull() || !ride->flags.has(RideFlag::tested)); t++)
            tick(1);
        EXPECT_FALSE(ride->ratings.isNull()) << "rated within " << kMaxTicksToRate << " ticks";
        lastRide = ride->id;
        return ride->ratings.excitement;
    }

    RideId lastRide = RideId::GetNull();
};

// Track over the pen sees its three middle rows: 18 tiles, at the pen's attraction value.
TEST_F(ZooRideViewBonus, TrackOverAPenSeesTheTilesWithinOne)
{
    const auto ride = buildRunOverPen(true);
    const auto views = PensSeenByRide(ride, pens(), speciesLookup());
    ASSERT_EQ(views.size(), 1u);
    EXPECT_EQ(views[0].tilesSeen, 18u);
    EXPECT_GT(views[0].attraction, 0u);
    EXPECT_EQ(views[0].attraction, AttractionValue(AudienceOf(views[0].pen, speciesLookup())));
    EXPECT_EQ(RideViewExcitementBonus(views), static_cast<int32_t>(18 * views[0].attraction / kRideViewBonusDivisor));
    EXPECT_EQ(
        GetContext()->GetSimModules().rideExcitementBonus(gameState(), *GetRide(ride)), RideViewExcitementBonus(views))
        << "the zoo module reports the same bonus to the rating pass";
}

TEST_F(ZooRideViewBonus, SameParkGivesTheSameBonus)
{
    const auto ride = buildRunOverPen(true);
    const auto first = PensSeenByRide(ride, pens(), speciesLookup());
    const auto second = PensSeenByRide(ride, pens(), speciesLookup());
    ASSERT_EQ(first.size(), second.size());
    for (size_t i = 0; i < first.size(); i++)
    {
        EXPECT_EQ(first[i].pen, second[i].pen);
        EXPECT_EQ(first[i].tilesSeen, second[i].tilesSeen);
        EXPECT_EQ(first[i].attraction, second[i].attraction);
    }
}

// A fenced field with no animals is no enclosure (D-102): nothing to watch, no bonus.
TEST_F(ZooRideViewBonus, EmptyPenGivesNothing)
{
    const auto ride = buildRunOverPen(false);
    EXPECT_TRUE(PensSeenByRide(ride, pens(), speciesLookup()).empty());
    EXPECT_EQ(GetContext()->GetSimModules().rideExcitementBonus(gameState(), *GetRide(ride)), 0);
}

TEST_F(ZooRideViewBonus, BonusIsCapped)
{
    const std::array<PenView, 2> views = { PenView{ EnclosureId::FromUnderlying(1), 200, 90 },
                                           PenView{ EnclosureId::FromUnderlying(2), 120, 80 } };
    EXPECT_EQ(RideViewExcitementBonus(views), kRideViewBonusCap);
    const std::array<PenView, 1> small = { PenView{ EnclosureId::FromUnderlying(1), 4, 8 } };
    EXPECT_EQ(RideViewExcitementBonus(small), 2);
}

// The rated monorail beside a zebra pen out-rates the same loop beside an empty fenced field by the view bonus.
TEST_F(ZooRideViewBonus, RatedExcitementIncludesTheView)
{
    const auto grass = ratedLoopExcitement(false);
    const auto withZebras = ratedLoopExcitement(true);
    ASSERT_GT(grass, 0);
    const auto bonus = RideViewExcitementBonus(PensSeenByRide(lastRide, pens(), speciesLookup()));
    RecordProperty("excitementGrass", grass);
    RecordProperty("excitementZebras", withZebras);
    RecordProperty("viewBonus", bonus);
    EXPECT_GT(bonus, 0);
    EXPECT_NEAR(withZebras - grass, bonus, 2) << "grass " << grass << ", zebras " << withZebras;
}
