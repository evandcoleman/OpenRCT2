/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M22b step 12 (D-3202, D-3205): the open track set is a pure predicate, and in open mode TrackPlaceAction::Query
// refuses a piece outside it, so track designs, plugins and peers cannot lay a piece that has no open art. RCT2 mode,
// shops and facilities are unchanged.

#include "ScopedOpenMode.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/track/TrackPlaceAction.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/rides/OpenTrackSet.h>
#include <string>
#include <variant>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr std::string_view kCarousel = "rct2.ride.mgr1";
    constexpr std::string_view kBurgerBar = "rct2.ride.burgb";
    constexpr uint8_t kLandHeight = 14;
    constexpr int32_t kGroundZ = kLandHeight * kCoordsZStep;
    constexpr TileCoordsXY kSpot{ 8, 8 };
    constexpr Direction kEast = 2;

    // The D-3202 set, spelled out so a change to it fails a test.
    constexpr std::array kMonorailPieces = {
        TrackElemType::beginStation,      TrackElemType::middleStation,        TrackElemType::endStation,
        TrackElemType::flat,              TrackElemType::leftQuarterTurn3Tiles, TrackElemType::rightQuarterTurn3Tiles,
        TrackElemType::flatToUp25,        TrackElemType::up25,                 TrackElemType::up25ToFlat,
        TrackElemType::flatToDown25,      TrackElemType::down25,               TrackElemType::down25ToFlat,
    };

    constexpr std::array kRefusedPieces = {
        TrackElemType::sBendLeft, TrackElemType::leftQuarterTurn5Tiles, TrackElemType::diagFlat,
        TrackElemType::leftQuarterTurn1Tile, TrackElemType::leftEighthToDiag, TrackElemType::flatToLeftBank,
    };

    bool messageIs(const GameActions::Result& result, StringId id)
    {
        const auto* message = std::get_if<StringId>(&result.errorMessage);
        return message != nullptr && *message == id;
    }
} // namespace

TEST(ZooOpenTrackSet, TheMonorailHasTheTwelveD3202Pieces)
{
    const auto pieces = OpenTrackPieces(RIDE_TYPE_MONORAIL);
    ASSERT_EQ(pieces.size(), kMonorailPieces.size());
    for (const auto piece : kMonorailPieces)
        EXPECT_NE(std::ranges::find(pieces, piece), pieces.end()) << static_cast<int>(piece);
}

TEST(ZooOpenTrackSet, ThePredicateRefusesWhatIsOutsideTheSet)
{
    for (const auto piece : kRefusedPieces)
        EXPECT_FALSE(IsOpenTrackPieceAllowed(RIDE_TYPE_MONORAIL, piece)) << static_cast<int>(piece);
    EXPECT_FALSE(IsOpenTrackPieceAllowed(RIDE_TYPE_FOOD_STALL, TrackElemType::flatTrack1x1A));
}

TEST(ZooOpenTrackSet, AnOpenMonorailFlatIsAllowed)
{
    // Red until the monorail joins kOpenTrackRideTypes, in the commit whose paint coverage is green (D-3204).
    EXPECT_TRUE(IsOpenTrackPieceAllowed(RIDE_TYPE_MONORAIL, TrackElemType::flat));
}

class ZooOpenTrackGate : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        for (const auto object : { kMonorail, kCarousel, kBurgerBar })
            if (context->GetObjectRepository().FindObject(object) == nullptr)
                GTEST_SKIP() << object << " is not installed in build/data/object";
        seed();
    }

    // A flat park with one ride of `object` created (no track), built in RCT2 mode.
    RideId buildRide(std::string_view object)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(24, 24).flatLand(kLandHeight).ownAll().ridesEnabled(true).ride(object);
        const auto result = builder.finish();
        EXPECT_TRUE(result.success) << result.error;
        return result.rides.empty() ? RideId::GetNull() : result.rides.front();
    }

    // The park switched to open mode after the ride was built (D-2825: the flag is saved with the park).
    void switchToOpenMode()
    {
        GetZooState(gameState()).features.openArtOnly = true;
    }

    GameActions::Result query(RideId ride, TrackElemType piece)
    {
        const GameActions::TrackPlaceAction place(
            ride, piece, GetRide(ride)->type, { kSpot.toCoordsXY(), kGroundZ, kEast }, 0, 0, 0, {}, false);
        return GameActions::Query(&place, gameState());
    }
};

TEST_F(ZooOpenTrackGate, OpenModeRefusesPiecesOutsideTheSetOnAMonorail)
{
    ScopedOpenMode openMode;
    const auto ride = buildRide(kMonorail);
    switchToOpenMode();
    for (const auto piece : kRefusedPieces)
    {
        const auto result = query(ride, piece);
        EXPECT_NE(result.error, GameActions::Status::ok) << static_cast<int>(piece);
        EXPECT_TRUE(messageIs(result, STR_ZOO_TRACK_PIECE_NOT_OPEN)) << static_cast<int>(piece);
    }
}

TEST_F(ZooOpenTrackGate, Rct2ModeBuildsTheSamePieces)
{
    const auto ride = buildRide(kMonorail);
    for (const auto piece : kRefusedPieces)
    {
        const auto result = query(ride, piece);
        EXPECT_FALSE(messageIs(result, STR_ZOO_TRACK_PIECE_NOT_OPEN)) << static_cast<int>(piece);
    }
    EXPECT_EQ(query(ride, TrackElemType::sBendLeft).error, GameActions::Status::ok);
}

TEST_F(ZooOpenTrackGate, AFlatCarouselAndAStallStillBuildInOpenMode)
{
    ScopedOpenMode openMode;
    const auto carousel = buildRide(kCarousel);
    switchToOpenMode();
    EXPECT_EQ(query(carousel, TrackElemType::flatTrack3x3).error, GameActions::Status::ok);
    const auto stall = buildRide(kBurgerBar);
    switchToOpenMode();
    EXPECT_EQ(query(stall, TrackElemType::flatTrack1x1A).error, GameActions::Status::ok);
}

TEST_F(ZooOpenTrackGate, AnOpenMonorailFlatIsAllowedInOpenMode)
{
    // Red until the monorail joins kOpenTrackRideTypes, in the commit whose paint coverage is green (D-3204).
    ScopedOpenMode openMode;
    const auto ride = buildRide(kMonorail);
    switchToOpenMode();
    EXPECT_EQ(query(ride, TrackElemType::flat).error, GameActions::Status::ok);
}

// The construction window hides a button when this answers false (RideConstruction.cpp, WidgetsForRefusedPieces).
TEST_F(ZooOpenTrackGate, TheConstructionWindowOffersExactlyWhatTheGateBuilds)
{
    ScopedOpenMode openMode;
    // Each buildRide rebuilds the park, so take the ride types as they come.
    const auto monorail = GetRide(buildRide(kMonorail))->type;
    const auto carousel = GetRide(buildRide(kCarousel))->type;
    const auto stall = GetRide(buildRide(kBurgerBar))->type;
    auto& state = gameState();
    for (const auto piece : kRefusedPieces)
        EXPECT_TRUE(Sim::IsTrackPieceOffered(state, monorail, piece)) << "RCT2 mode offers all";
    switchToOpenMode();
    for (const auto piece : kRefusedPieces)
        EXPECT_FALSE(Sim::IsTrackPieceOffered(state, monorail, piece)) << static_cast<int>(piece);
    EXPECT_TRUE(Sim::IsTrackPieceOffered(state, carousel, TrackElemType::flatTrack3x3));
    EXPECT_TRUE(Sim::IsTrackPieceOffered(state, stall, TrackElemType::flatTrack1x1A));
}
