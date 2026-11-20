/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M19: ride building inside a pen is refused in the game actions' Query (D-2901), so the server decides and every peer
// agrees. Each placement is checked through the real action. An upstream park (no species loaded) is unchanged.

#include "ZooTestFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/scenery/SmallSceneryPlaceAction.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/RideThroughExhibit.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/MazePlaceTrackAction.h>
#include <openrct2/actions/ride/MazeSetTrackAction.h>
#include <openrct2/actions/ride/RideEntranceExitPlaceAction.h>
#include <openrct2/actions/track/TrackPlaceAction.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/TrackDesign.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/WallElement.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

#include <array>
#include <chrono>
#include <iostream>
#include <variant>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr std::string_view kSuspendedMonorail = "rct2.ride.smono";
    constexpr std::string_view kBurgerBar = "rct2.ride.burgb";
    constexpr std::string_view kHedgeMaze = "rct2.ride.hmaze";
    constexpr std::string_view kFence = "zoo.wall.fence_steel"; // holds a zebra
    constexpr TileCoordsXY kZebra{ 12, 12 };
    constexpr uint8_t kLandHeight = 14;
    constexpr int32_t kGroundZ = kLandHeight * kCoordsZStep;
    // The pen is x 8..13, y 8..13.
    constexpr TileCoordsXY kPenFrom{ 8, 8 };
    constexpr TileCoordsXY kPenTo{ 13, 13 };
    constexpr TileCoordsXY kInside{ 10, 10 };
    constexpr TileCoordsXY kElsewhere{ 3, 3 };
    constexpr Direction kEast = 2;

    bool messageIs(const GameActions::Result& result, StringId id)
    {
        const auto* message = std::get_if<StringId>(&result.errorMessage);
        return message != nullptr && *message == id;
    }

    std::string describe(const GameActions::Result& result)
    {
        return "status " + std::to_string(static_cast<int32_t>(result.error)) + ": " + result.getErrorMessage();
    }
} // namespace

class ZooBuildRefusal : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kMonorail) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
        seed();
    }

    // A 24x24 park with the ride object `rideObject` created (no track) and a fenced 6x6 pen at x 8..13, y 8..13.
    // `animal`: a zebra stands in the ring, which is what makes the fenced area a pen (M19 review).
    RideId buildPark(std::string_view rideObject, bool zoo = true, bool ridesOn = false, bool animal = true)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(24, 24).flatLand(kLandHeight).ownAll();
        if (ridesOn)
            builder.ridesEnabled(true);
        if (!zoo)
            builder.unloadSpecies(ScriptedParkBuilder::kEverySpeciesObject);
        builder.fenceRect(kPenFrom, kPenTo, kFence);
        if (zoo && animal)
            builder.animal(kZebra, "zoo.animal.zebra");
        builder.ride(rideObject);
        const auto result = builder.finish();
        EXPECT_TRUE(result.success) << result.error;
        return result.rides.empty() ? RideId::GetNull() : result.rides.front();
    }

    GameActions::Result queryTrack(RideId ride, TrackElemType piece, const TileCoordsXY& tile, int32_t z)
    {
        const GameActions::TrackPlaceAction place(
            ride, piece, GetRide(ride)->type, { tile.toCoordsXY(), z, kEast }, 0, 0, 0, {}, false);
        return GameActions::Query(&place, gameState());
    }
};

TEST_F(ZooBuildRefusal, LowTrackInAPenIsRefused)
{
    const auto ride = buildPark(kMonorail);
    const auto result = queryTrack(ride, TrackElemType::flat, kInside, kGroundZ + 16);
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_TRUE(messageIs(result, STR_ZOO_TRACK_TOO_LOW_IN_PEN)) << describe(result);
}

// M19 review P1: a decorative fence around a flat ride or a station is not a pen. The same ring refuses once a zebra
// stands in it (LowTrackInAPenIsRefused).
TEST_F(ZooBuildRefusal, ALowPieceInsideAFenceWithNoAnimalIsAllowed)
{
    const auto ride = buildPark(kMonorail, true, false, false);
    const auto result = queryTrack(ride, TrackElemType::flat, kInside, kGroundZ);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooBuildRefusal, TrackOverAPenAtTheClearanceHeightIsAllowed)
{
    const auto ride = buildPark(kMonorail);
    const auto result = queryTrack(ride, TrackElemType::flat, kInside, kGroundZ + 48);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

// The same height clears a monorail and not a suspended monorail, whose car hangs 10 below its track (D-2906).
TEST_F(ZooBuildRefusal, HangingTrackIsMeasuredFromItsCar)
{
    const auto ride = buildPark(kSuspendedMonorail);
    const auto low = queryTrack(ride, TrackElemType::flat, kInside, kGroundZ + 48);
    EXPECT_TRUE(messageIs(low, STR_ZOO_TRACK_TOO_LOW_IN_PEN)) << describe(low);
    const auto high = queryTrack(ride, TrackElemType::flat, kInside, kGroundZ + 64);
    EXPECT_EQ(high.error, GameActions::Status::ok) << describe(high);
}

// M19 review P1: a stall's path side removes the walls on the tile it meets (WallRemoveIntersectingWalls, for every
// flat-track piece that connects to a path), which would silently open a pen's fence. Every side and direction is
// tried: whichever way a stall faces, no wall of the pen's ring may go, and some placement must be refused (else this
// proves nothing).
TEST_F(ZooBuildRefusal, AStallBesideAPenNeverCutsItsFence)
{
    if (context->GetObjectRepository().FindObject(kBurgerBar) == nullptr)
        GTEST_SKIP() << "the burger bar object is not installed";
    const auto ringWalls = [] {
        size_t walls = 0;
        for (int32_t y = kPenFrom.y - 1; y <= kPenTo.y + 1; y++)
            for (int32_t x = kPenFrom.x - 1; x <= kPenTo.x + 1; x++)
                for (const auto* wall : TileElementsView<WallElement>(TileCoordsXY{ x, y }))
                    walls += wall->isGhost() ? 0 : 1;
        return walls;
    };
    std::string cut;
    size_t refused = 0;
    const std::array<TileCoordsXY, 4> spots = { TileCoordsXY{ 10, kPenTo.y + 1 }, TileCoordsXY{ 10, kPenFrom.y - 1 },
                                                TileCoordsXY{ kPenTo.x + 1, 10 }, TileCoordsXY{ kPenFrom.x - 1, 10 } };
    for (const auto& spot : spots)
    {
        for (Direction direction = 0; direction < 4; direction++)
        {
            const auto ride = buildPark(kBurgerBar, true, true);
            const auto before = ringWalls();
            ASSERT_GT(before, 0u);
            const GameActions::TrackPlaceAction place(
                ride, TrackElemType::flatTrack1x1A, GetRide(ride)->type, { spot.toCoordsXY(), kGroundZ, direction }, 0, 0, 0, {},
                false);
            const auto result = GameActions::Execute(&place, gameState());
            tick(1); // an executed action is queued and applied on the next tick
            refused += result.error == GameActions::Status::ok ? 0 : 1;
            if (ringWalls() != before)
                cut += " (" + std::to_string(spot.x) + "," + std::to_string(spot.y) + ") dir " + std::to_string(direction) + ";";
        }
    }
    EXPECT_EQ(cut, "") << "placements that removed a fence wall";
    EXPECT_GT(refused, 0u) << "some placement faces the fence and is refused";
}

TEST_F(ZooBuildRefusal, AStallBesideADecorativeFenceStillBuildsAndOpensIt)
{
    if (context->GetObjectRepository().FindObject(kBurgerBar) == nullptr)
        GTEST_SKIP() << "the burger bar object is not installed";
    const auto ride = buildPark(kBurgerBar, true, true, false);
    for (Direction direction = 0; direction < 4; direction++)
    {
        const GameActions::TrackPlaceAction place(
            ride, TrackElemType::flatTrack1x1A, GetRide(ride)->type, { TileCoordsXY{ 10, 14 }.toCoordsXY(), kGroundZ, direction },
            0, 0, 0, {}, false);
        EXPECT_EQ(GameActions::Query(&place, gameState()).error, GameActions::Status::ok) << "dir " << int32_t{ direction };
    }
}

TEST_F(ZooBuildRefusal, LowTrackElsewhereAPenIsAllowed)
{
    const auto ride = buildPark(kMonorail);
    const auto result = queryTrack(ride, TrackElemType::flat, kElsewhere, kGroundZ);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooBuildRefusal, TheServerRefusesAnActionAClientSent)
{
    // The refusal is in Query and reads map state only, so executing a refused piece fails the same way (no
    // client-side gate to skip).
    const auto ride = buildPark(kMonorail);
    const GameActions::TrackPlaceAction place(
        ride, TrackElemType::flat, GetRide(ride)->type, { kInside.toCoordsXY(), kGroundZ + 16, kEast }, 0, 0, 0, {}, false);
    const auto result = GameActions::Execute(&place, gameState());
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_TRUE(messageIs(result, STR_ZOO_TRACK_TOO_LOW_IN_PEN)) << describe(result);
}

TEST_F(ZooBuildRefusal, AMazeInAPenIsRefused)
{
    if (context->GetObjectRepository().FindObject(kHedgeMaze) == nullptr)
        GTEST_SKIP() << "the hedge maze object is not installed";
    const auto ride = buildPark(kHedgeMaze, true, true);
    const CoordsXYZ spot{ kInside.toCoordsXY().toTileStart(), kGroundZ };
    const GameActions::MazePlaceTrackAction place(spot, ride, 0);
    const auto placed = GameActions::Query(&place, gameState());
    EXPECT_TRUE(messageIs(placed, STR_ZOO_MAZE_IN_PEN)) << describe(placed);
    const GameActions::MazeSetTrackAction set({ spot, 0 }, true, ride, GameActions::MazeBuildMode::build);
    const auto built = GameActions::Query(&set, gameState());
    EXPECT_TRUE(messageIs(built, STR_ZOO_MAZE_IN_PEN)) << describe(built);
}

TEST_F(ZooBuildRefusal, AMazeOutsideAPenIsAllowed)
{
    if (context->GetObjectRepository().FindObject(kHedgeMaze) == nullptr)
        GTEST_SKIP() << "the hedge maze object is not installed";
    const auto ride = buildPark(kHedgeMaze, true, true);
    const GameActions::MazePlaceTrackAction place({ kElsewhere.toCoordsXY().toTileStart(), kGroundZ }, ride, 0);
    const auto result = GameActions::Query(&place, gameState());
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

// A track design places through the same track piece action, so its pieces meet the same refusal and the player sees
// the piece-level message, not a generic one.
class ZooBuildRefusalDesign : public ZooBuildRefusal
{
protected:
    static TrackDesign stationDesign(ride_type_t type)
    {
        TrackDesign design;
        design.trackAndVehicle.rtdIndex = type;
        for (const auto piece : { TrackElemType::beginStation, TrackElemType::middleStation, TrackElemType::endStation })
        {
            TrackDesignTrackElement element;
            element.type = piece;
            design.trackElements.push_back(element);
        }
        return design;
    }

    GameActions::Result queryDesignAt(RideId rideId, const TileCoordsXY& tile)
    {
        auto* ride = GetRide(rideId);
        return TrackDesignPlace(stationDesign(ride->type), {}, false, *ride, { tile.toCoordsXY(), kGroundZ, kEast });
    }
};

TEST_F(ZooBuildRefusalDesign, ADesignWithLowPiecesInAPenIsRefusedWithThePieceMessage)
{
    const auto ride = buildPark(kMonorail);
    const auto result = queryDesignAt(ride, { 9, 10 });
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_TRUE(messageIs(result, STR_ZOO_TRACK_TOO_LOW_IN_PEN)) << describe(result);
}

TEST_F(ZooBuildRefusalDesign, ADesignOutsideAPenIsAllowed)
{
    const auto ride = buildPark(kMonorail);
    const auto result = queryDesignAt(ride, { 2, 2 });
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooBuildRefusalDesign, UpstreamParkAllowsADesignInABarrierRing)
{
    const auto ride = buildPark(kMonorail, false);
    const auto result = queryDesignAt(ride, { 9, 10 });
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooBuildRefusal, UpstreamParkAllowsLowTrackInABarrierRing)
{
    const auto ride = buildPark(kMonorail, false);
    const auto result = queryTrack(ride, TrackElemType::flat, kInside, kGroundZ + 16);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooBuildRefusal, UpstreamParkAllowsAMazeInABarrierRing)
{
    if (context->GetObjectRepository().FindObject(kHedgeMaze) == nullptr)
        GTEST_SKIP() << "the hedge maze object is not installed";
    const auto ride = buildPark(kHedgeMaze, false);
    const GameActions::MazePlaceTrackAction place({ kInside.toCoordsXY().toTileStart(), kGroundZ }, ride, 0);
    const auto result = GameActions::Query(&place, gameState());
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

// A ride's entrance and exit stand beside its station. The station is built first and the fence closes around it
// afterwards (the only way a station is in a pen), so the entrance spot is a pen tile.
class ZooBuildRefusalEntrance : public ZooBuildRefusal
{
protected:
    // A monorail station on (9..11, 10) inside the pen's footprint, overhead so the pen holds, then the ring and its zebra.
    static constexpr int32_t kStationZ = kGroundZ + 48;
    // Returns the ride.
    RideId buildStationThenFence(bool zoo, bool animal = true)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(24, 24).flatLand(kLandHeight).ownAll();
        if (!zoo)
            builder.unloadSpecies(ScriptedParkBuilder::kEverySpeciesObject);
        builder.ride(kMonorail);
        const std::array<TrackElemType, 3> station = { TrackElemType::beginStation, TrackElemType::middleStation,
                                                       TrackElemType::endStation };
        builder.trackRun(station, { 9, 10 }, kEast, kStationZ);
        builder.fenceRect(kPenFrom, kPenTo, kFence);
        if (zoo && animal)
            builder.animal(kZebra, "zoo.animal.zebra");
        const auto result = builder.finish();
        EXPECT_TRUE(result.success) << result.error;
        return result.rides.empty() ? RideId::GetNull() : result.rides.front();
    }

    GameActions::Result queryEntranceExit(RideId ride, const TileCoordsXY& tile, bool isExit)
    {
        const GameActions::RideEntranceExitPlaceAction place(tile.toCoordsXY(), 1, ride, StationIndex::FromUnderlying(0), isExit);
        return GameActions::Query(&place, gameState());
    }
};

TEST_F(ZooBuildRefusalEntrance, AnEntranceInAPenIsRefused)
{
    const auto ride = buildStationThenFence(true);
    const auto result = queryEntranceExit(ride, { 10, 11 }, false);
    EXPECT_TRUE(messageIs(result, STR_ZOO_ENTRANCE_IN_PEN)) << describe(result);
}

TEST_F(ZooBuildRefusalEntrance, AnEntranceInsideAFenceWithNoAnimalIsAllowed)
{
    const auto ride = buildStationThenFence(true, false);
    const auto result = queryEntranceExit(ride, { 10, 11 }, false);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooBuildRefusalEntrance, AnExitInAPenIsRefused)
{
    const auto ride = buildStationThenFence(true);
    const auto result = queryEntranceExit(ride, { 11, 11 }, true);
    EXPECT_TRUE(messageIs(result, STR_ZOO_ENTRANCE_IN_PEN)) << describe(result);
}

TEST_F(ZooBuildRefusalEntrance, UpstreamParkAllowsAnEntranceInABarrierRing)
{
    const auto ride = buildStationThenFence(false);
    const auto result = queryEntranceExit(ride, { 10, 11 }, false);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

// M19: nothing a keeper or an animal depends on is put where a pylon stands (D-2815). The ride-through exhibit's
// monorail runs over the pen on x = 12 with footings on (12, 20) and (12, 24).
class ZooBuildRefusalFooting : public ZooBuildRefusal
{
protected:
    static constexpr TileCoordsXY kFooting{ 12, 20 };
    static constexpr TileCoordsXY kBesideFooting{ 11, 20 };
    static constexpr std::string_view kTrough = "zoo.scenery_small.water_trough";

    void buildExhibit(RideThroughPen pen, bool zoo)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        BuildRideThrough(builder, pen, 0);
        if (!zoo)
            builder.unloadSpecies(ScriptedParkBuilder::kEverySpeciesObject);
        const auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        ASSERT_NE(context->GetObjectManager().LoadObject(kTrough), nullptr);
    }

    GameActions::Result queryTrough(const TileCoordsXY& tile)
    {
        const auto index = context->GetObjectManager().GetLoadedObjectEntryIndex(kTrough);
        const auto z = MapGetSurfaceElementAt(tile)->getBaseZ();
        const GameActions::SmallSceneryPlaceAction place(
            { tile.toCoordsXY(), z, 0 }, 0, index, Drawing::Colour::black, Drawing::Colour::black, Drawing::Colour::black);
        return GameActions::Query(&place, gameState());
    }

    GameActions::Result queryAnimal(const TileCoordsXY& tile)
    {
        const auto species = context->GetObjectManager().GetLoadedObjectEntryIndex("zoo.animal.zebra");
        const Zoo::AnimalPlaceAction place(tile.toCoordsXY(), species);
        return GameActions::Query(&place, gameState());
    }
};

TEST_F(ZooBuildRefusalFooting, ATroughOnAFootingIsRefused)
{
    buildExhibit(RideThroughPen::zebrasUnderTrack, true);
    const auto result = queryTrough(kFooting);
    EXPECT_TRUE(messageIs(result, STR_ZOO_ON_FOOTING)) << describe(result);
}

// M19 review P1: a trough already standing where overhead track would put a support is not walled in by the build.
TEST_F(ZooBuildRefusalFooting, OverheadTrackWhoseFootingLandsOnATroughIsRefused)
{
    const auto ride = buildPark(kMonorail);
    ASSERT_NE(context->GetObjectManager().LoadObject(kTrough), nullptr);
    const TileCoordsXY footing{ 10, 10 };
    const TileCoordsXY beside{ 11, 10 };
    const auto troughIndex = context->GetObjectManager().GetLoadedObjectEntryIndex(kTrough);
    const GameActions::SmallSceneryPlaceAction trough(
        { footing.toCoordsXY(), MapGetSurfaceElementAt(footing)->getBaseZ(), 0 }, 0, troughIndex, Drawing::Colour::black,
        Drawing::Colour::black, Drawing::Colour::black);
    ASSERT_EQ(GameActions::Execute(&trough, gameState()).error, GameActions::Status::ok);
    tick(1); // an executed action is queued and applied on the next tick

    const auto refused = queryTrack(ride, TrackElemType::flat, footing, kGroundZ + 48);
    EXPECT_NE(refused.error, GameActions::Status::ok) << "the support would land on the trough";
    const auto allowed = queryTrack(ride, TrackElemType::flat, beside, kGroundZ + 48);
    EXPECT_EQ(allowed.error, GameActions::Status::ok) << "a tile that carries no support is fine: " << describe(allowed);
}

TEST_F(ZooBuildRefusalFooting, ATroughBesideAFootingIsAllowed)
{
    buildExhibit(RideThroughPen::zebrasUnderTrack, true);
    const auto result = queryTrough(kBesideFooting);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

// A ring with no animal is a fence, not a pen (M19 review, D-2902): it has no footings to keep clear.
TEST_F(ZooBuildRefusalFooting, ATroughInARingWithNoAnimalsIsAllowed)
{
    buildExhibit(RideThroughPen::grassUnderTrack, true);
    const auto result = queryTrough(kFooting);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooBuildRefusalFooting, AnAnimalOnAFootingIsRefused)
{
    buildExhibit(RideThroughPen::zebrasUnderTrack, true);
    const auto result = queryAnimal(kFooting);
    EXPECT_TRUE(messageIs(result, STR_ZOO_ON_FOOTING)) << describe(result);
}

TEST_F(ZooBuildRefusalFooting, AnAnimalBesideAFootingIsAllowed)
{
    buildExhibit(RideThroughPen::zebrasUnderTrack, true);
    const auto result = queryAnimal(kBesideFooting);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

TEST_F(ZooBuildRefusalFooting, UpstreamParkAllowsSceneryOnTheSameTile)
{
    buildExhibit(RideThroughPen::grassUnderTrack, false);
    const auto result = queryTrough(kFooting);
    EXPECT_EQ(result.error, GameActions::Status::ok) << describe(result);
}

// M19 review item 5: what a ghost update costs. A ghost update asks the refusal once per tile of the piece (a flat
// ride) or of the whole design (a track design) before the build is allowed. Run by hand:
//   --gtest_also_run_disabled_tests --gtest_filter='ZooBuildRefusalBench.*'
class ZooBuildRefusalBench : public ZooBuildRefusal
{
protected:
    // Mean milliseconds for one ghost update asking for `tiles` ground-level tiles in the open part of a 64x64 park.
    double ghostUpdateMs(const std::vector<TileCoordsXY>& tiles)
    {
        constexpr int32_t kReps = 20;
        const auto start = std::chrono::steady_clock::now();
        for (int32_t rep = 0; rep < kReps; rep++)
            for (const auto& tile : tiles)
                (void)Sim::BuildRefusal(
                    gameState(), { Sim::BuildAttemptKind::trackPiece, tile, kGroundZ, GetRide(rideId)->type });
        const std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
        return elapsed.count() / kReps;
    }

    static std::vector<TileCoordsXY> block(int32_t x0, int32_t y0, int32_t w, int32_t h)
    {
        std::vector<TileCoordsXY> tiles;
        for (int32_t y = y0; y < y0 + h; y++)
            for (int32_t x = x0; x < x0 + w; x++)
                tiles.push_back({ x, y });
        return tiles;
    }

    RideId rideId{};
};

TEST_F(ZooBuildRefusalBench, DISABLED_GhostUpdateInAnOpenField)
{
    ScriptedParkBuilder builder(gameState(), *context);
    builder.map(64, 64).flatLand(kLandHeight).ownAll().fenceRect({ 50, 50 }, { 55, 55 }, "zoo.wall.fence_steel").animal({ 52, 52 }, "zoo.animal.zebra");
    builder.ride(kMonorail);
    const auto result = builder.finish();
    ASSERT_TRUE(result.success) << result.error;
    rideId = result.rides.front();
    std::cout << "flat ride, 16 tiles: " << ghostUpdateMs(block(10, 10, 4, 4)) << " ms per ghost update\n";
    std::cout << "track design, 200 blocks: " << ghostUpdateMs(block(5, 20, 25, 8)) << " ms per ghost update\n";
}

// The worst case for the flood: a loose animal in the park makes every ground tile ask where its ring ends.
TEST_F(ZooBuildRefusalBench, DISABLED_GhostUpdateWithALooseAnimalAbout)
{
    ScriptedParkBuilder builder(gameState(), *context);
    builder.map(64, 64).flatLand(kLandHeight).ownAll().fenceRect({ 50, 50 }, { 55, 55 }, "zoo.wall.fence_steel").animal({ 52, 52 }, "zoo.animal.zebra");
    builder.ride(kMonorail);
    const auto result = builder.finish();
    ASSERT_TRUE(result.success) << result.error;
    for (auto* animal : EntityList<Animal>()) // it has got out: loose, in the open field
    {
        animal->state = AnimalState::unhoused;
        animal->x = 40 * kCoordsXYStep + kCoordsXYHalfTile;
        animal->y = 40 * kCoordsXYStep + kCoordsXYHalfTile;
    }
    rideId = result.rides.front();
    std::cout << "loose animal, flat ride, 16 tiles: " << ghostUpdateMs(block(10, 10, 4, 4)) << " ms per ghost update\n";
    std::cout << "loose animal, track design, 200 blocks: " << ghostUpdateMs(block(5, 20, 25, 8)) << " ms per ghost update\n";
}
