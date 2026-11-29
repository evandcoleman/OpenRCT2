/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M30 (D-3784, D-3785, D-3789): a layout's `rides[]` parse, validate and build piece by piece through the builder, and a
// failure names the piece's JSON path. The fixture is the ride-through monorail loop (MonorailLoopPieces(2, 6) from (6, 30)
// heading east) over a zebra pen on a 36x36 map.

#include "SupportPaintCapture.h"
#include "ZooRideFixture.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/management/Marketing.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/paint/support/MetalSupports.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/TrackData.h>
#include <openrct2/ride/ted/TrackElementDescriptor.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/SmallSceneryElement.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/world/tile_element/TrackElement.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/TrackCursor.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <set>
#include <string>
#include <tuple>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr uint32_t kRiders = 6;
    constexpr uint32_t kRideTicks = 4800;
    constexpr TileCoordsXY kRidersFrom{ 6, 34 };

    std::string Describe(const std::vector<LayoutError>& errors)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + FormatLayoutError("m30-monorail.json", error);
        return text;
    }

    bool HasError(const std::vector<LayoutError>& errors, const std::string& path, const std::string& fragment)
    {
        return std::any_of(errors.begin(), errors.end(), [&](const LayoutError& error) {
            return error.path == path && error.message.find(fragment) != std::string::npos;
        });
    }

    using TileKey = std::tuple<int32_t, int32_t>;

    std::set<TileKey> TrackTilesOnTheMap(RideId ride, int32_t mapSize)
    {
        std::set<TileKey> tiles;
        for (int32_t y = 0; y < mapSize; y++)
            for (int32_t x = 0; x < mapSize; x++)
                for (const auto* el : TileElementsView<TrackElement>(TileCoordsXY{ x, y }))
                    if (el->getRideIndex() == ride)
                        tiles.insert({ x, y });
        return tiles;
    }
} // namespace

class ZooLayoutRides : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kMonorail) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
        seed();
    }

    json_t fixture()
    {
        return Json::ReadFromFile(std::string(ZOO_TEST_DATA_DIR) + "/layouts/m30-monorail.json");
    }

    ParsedLayout parse(const json_t& document)
    {
        return ParseLayout(document, "/layouts", [](const std::string&) -> World::MapGenerator::HeightMap {
            throw std::runtime_error("no PNG");
        });
    }

    LayoutBuildResult build(const json_t& document)
    {
        auto parsed = parse(document);
        EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed.errors);
        const auto objectErrors = CheckLayoutObjects(parsed.layout, context->GetObjectRepository());
        EXPECT_TRUE(objectErrors.empty()) << Describe(objectErrors);
        if (!parsed.errors.empty() || !objectErrors.empty())
            return {};
        return BuildLayoutPark(gameState(), *context, parsed.layout);
    }
};

TEST_F(ZooLayoutRides, FixtureLoopBuildsAndOpens)
{
    const auto built = build(fixture());
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    ASSERT_EQ(built.park.rides.size(), 1u);
    const auto* ride = GetRide(built.park.rides.front());
    ASSERT_NE(ride, nullptr);
    EXPECT_EQ(ride->status, RideStatus::open);
    EXPECT_EQ(ride->getName(), "Test Monorail");
    EXPECT_EQ(ride->price[0], 0);
    // D-3785: the layout never turns the player's ride menu on; the ride runs anyway.
    EXPECT_TRUE(Sim::RidesHidden(gameState()));
}

TEST_F(ZooLayoutRides, GuestsRideWithRidesOff)
{
    const auto built = build(fixture());
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    ASSERT_EQ(built.park.rides.size(), 1u);
    const auto rideId = built.park.rides.front();
    const auto riders = ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                            .currentRide(rideId)
                            .boardRiders(kRidersFrom, kRiders)
                            .finish();
    ASSERT_TRUE(riders.success) << riders.error;

    tick(kRideTicks);

    const auto* ride = GetRide(rideId);
    ASSERT_NE(ride, nullptr);
    EXPECT_GT(ride->totalCustomers, 0u) << "no guest rode the layout's monorail in " << kRideTicks << " ticks";
    EXPECT_TRUE(Sim::RidesHidden(gameState()));
}

// With the climb and the descent flattened, side B runs at ground level into the pen. Pieces 0..2 are the station, 3..4
// the flats, 5 the turn and 6..9 the flattened climb (y 28..25), so piece 10 is the first on y 24, inside the pen.
TEST_F(ZooLayoutRides, BlockedPieceNamesItsJsonPath)
{
    auto document = fixture();
    auto& pieces = document["rides"][0]["track"]["pieces"];
    for (auto& piece : pieces)
    {
        const auto name = piece.get<std::string>();
        if (name.find("25") != std::string::npos)
            piece = "flat";
    }
    const auto built = build(document);
    ASSERT_FALSE(built.success());
    EXPECT_EQ(built.errorPath, "$.rides[0].track.pieces[10]") << built.park.error;
}

TEST_F(ZooLayoutRides, UnknownPieceIsAParseError)
{
    auto document = fixture();
    document["rides"][0]["track"]["pieces"][3] = "verticalLoop";
    const auto parsed = parse(document);
    EXPECT_TRUE(HasError(parsed.errors, "$.rides[0].track.pieces[3]", "expected one of")) << Describe(parsed.errors);
}

TEST_F(ZooLayoutRides, EntranceNotBesideStationIsRejected)
{
    auto document = fixture();
    // (10, 31) is beside the second flat after the station, not beside a station piece.
    document["rides"][0]["entrance"] = json_t::array({ 10, 31 });
    const auto parsed = parse(document);
    EXPECT_TRUE(HasError(parsed.errors, "$.rides[0].entrance", "station")) << Describe(parsed.errors);
}

// D-3789: `staff.mechanics` hires that many mechanics once the rides are in.
TEST_F(ZooLayoutRides, StaffMechanicsAreHired)
{
    auto document = fixture();
    document["staff"] = json_t::object({ { "mechanics", 1 } });
    const auto built = build(document);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    size_t mechanics = 0;
    for (const auto* staff : EntityList<Staff>())
        mechanics += staff->isMechanic() ? 1 : 0;
    EXPECT_EQ(mechanics, 1u);
}

// trackRun and the layout builder step through a run with the same cursor: the ride-through loop covers exactly the tiles
// NextTrackCursor and TrackPieceTiles give it, and ends where it began.
TEST_F(ZooLayoutRides, TrackRunMatchesNextTrackCursor)
{
    ScriptedParkBuilder builder(gameState(), *context);
    BuildRideThrough(builder, RideThroughPen::grassUnderTrack, 0);
    const auto result = builder.finish();
    ASSERT_TRUE(result.success) << result.error;
    ASSERT_EQ(result.rides.size(), 1u);

    const TrackCursor start{ { kRideThroughStation.toCoordsXY(), 14 * kCoordsZStep }, kLoopDirection };
    TrackCursor cursor = start;
    std::set<TileKey> expected;
    for (const auto piece : MonorailLoopPieces(kRideThroughFlatsA, kRideThroughOverFlats))
    {
        for (const auto& tile : TrackPieceTiles(piece, cursor))
            expected.insert({ tile.x, tile.y });
        const auto next = NextTrackCursor(piece, cursor);
        ASSERT_TRUE(next.has_value());
        cursor = *next;
    }
    EXPECT_EQ(cursor, start) << "the loop closes where it began";
    EXPECT_EQ(expected.size(), 42u + 3u * 4u) << "42 pieces, four of them 3-tile turns over four tiles";
    EXPECT_EQ(TrackTilesOnTheMap(result.rides.front(), kRideThroughMapSize), expected);
}

// ---- S2 (D-3787): what stands under a ride ----
namespace
{
    // The ride-through loop's side B runs along x = 12 at ground + 48 over y 19..24: piece 10 is on y 24 and piece 15 on
    // y 19, so piece 12 is on (12, 22), where both coordinates are even and the flat's alternating support paints, and
    // piece 13 is on (12, 21), where they differ and it does not.
    constexpr size_t kPieceOnEvenTile = 12;

    // The fixture without its pen, with a 1-wide strip of `what` crossing side B on row `y`.
    json_t WithStripUnderSideB(json_t document, const std::string& what, int32_t y)
    {
        document["pens"] = json_t::array();
        if (what == "water")
            document["water"] = json_t::array({ { { "level", 16 }, { "rects", json_t::array({ json_t::array({ 9, y, 14, y }) }) } } });
        else
            document["paths"].push_back({ { "from", json_t::array({ 9, y }) }, { "to", json_t::array({ 14, y }) } });
        return document;
    }

    bool HasSmallScenery(const TileCoordsXY& tile)
    {
        auto view = TileElementsView<SmallSceneryElement>(tile);
        return view.begin() != view.end();
    }
} // namespace

// Foliage and scatter, in the pen and out of it, keep off every tile the ride stands on (D-3787). Pen foliage and a pen
// scatter go in before the ride: a tree under the track would block it.
TEST_F(ZooLayoutRides, PenFoliageAndScatterAvoidTrackTiles)
{
    auto document = fixture();
    auto& pen = document["pens"][0];
    pen["habitat"] = { { "foliage", 12 } };
    pen["scatter"] = { { "objects", { { { "id", "rct2.scenery_small.tcf" } } } }, { "density", 1.0 }, { "seed", 1 } };
    document["scatter"] = json_t::array({ { { "region", { { "rects", json_t::array({ json_t::array({ 2, 11, 14, 33 }) }) } } },
                                            { "objects", { { { "id", "rct2.scenery_small.tcf" } } } },
                                            { "density", 1.0 },
                                            { "seed", 7 } } });
    const auto built = build(document);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    ASSERT_EQ(built.park.rides.size(), 1u);

    auto rideTiles = TrackTilesOnTheMap(built.park.rides.front(), kRideThroughMapSize);
    rideTiles.insert({ 6, 31 });
    rideTiles.insert({ 8, 31 });
    for (const auto& [x, y] : rideTiles)
        EXPECT_FALSE(HasSmallScenery({ x, y })) << "scenery under the ride at " << x << "," << y;
    EXPECT_TRUE(HasSmallScenery({ 11, 22 })) << "the pen next to the track is planted";
    EXPECT_TRUE(HasSmallScenery({ 13, 31 })) << "the region outside the loop is planted";
}

TEST_F(ZooLayoutRides, SupportOnARiverTileIsRejected)
{
    const auto built = build(WithStripUnderSideB(fixture(), "water", 22));
    ASSERT_FALSE(built.success());
    EXPECT_EQ(built.errorPath, "$.rides[0].track.pieces[" + std::to_string(kPieceOnEvenTile) + "]") << built.park.error;
    EXPECT_NE(built.park.error.find("water"), std::string::npos) << built.park.error;
}

TEST_F(ZooLayoutRides, SupportOnAPathTileIsRejected)
{
    const auto built = build(WithStripUnderSideB(fixture(), "path", 22));
    ASSERT_FALSE(built.success());
    EXPECT_EQ(built.errorPath, "$.rides[0].track.pieces[" + std::to_string(kPieceOnEvenTile) + "]") << built.park.error;
    EXPECT_NE(built.park.error.find("path"), std::string::npos) << built.park.error;
}

// A 1-wide river crosses under a straight where the straight's alternating support skips its tile, and is refused one
// row over, where the support would stand in it: parity decides (D-3787).
TEST_F(ZooLayoutRides, OneWideRiverCrossedOnOffParityBuilds)
{
    const auto onParity = build(WithStripUnderSideB(fixture(), "water", 22));
    EXPECT_FALSE(onParity.success()) << "the support on (12, 22) stands in the river";

    const auto offParity = build(WithStripUnderSideB(fixture(), "water", 21));
    ASSERT_TRUE(offParity.success()) << offParity.errorPath << ": " << offParity.park.error;
    const auto* surface = MapGetSurfaceElementAt(TileCoordsXY{ 12, 21 });
    ASSERT_NE(surface, nullptr);
    EXPECT_GT(surface->getWaterHeight(), surface->getBaseZ()) << "the river is under the track";
}

// ---- review P1s: the support check follows the monorail's painter ----
namespace
{
    constexpr int32_t kRaisedZ = 20; // land-height units: ground (14) + 48 world z

    // One ride from `start` heading east at kRaisedZ: a three-piece station, then `more` pieces; left closed, so the run
    // need not close. Entrance and exit beside the begin and end stations, on the -y side.
    json_t RaisedRun(const TileCoordsXY& start, const std::vector<std::string>& more)
    {
        json_t pieces = json_t::array({ "beginStation", "middleStation", "endStation" });
        for (const auto& piece : more)
            pieces.push_back(piece);
        auto document = json_t::parse(R"({ "schemaVersion": 1, "map": { "width": 36, "height": 36 }, "terrain": { "baseHeight": 14 } })");
        document["rides"] = json_t::array({ { { "object", "rct2.ride.mono1" },
                                              { "track",
                                                { { "start", json_t::array({ start.x, start.y }) },
                                                  { "z", kRaisedZ },
                                                  { "direction", "east" },
                                                  { "pieces", pieces } } },
                                              { "entrance", json_t::array({ start.x, start.y - 1 }) },
                                              { "exit", json_t::array({ start.x + 2, start.y - 1 }) },
                                              { "open", false } } });
        return document;
    }

    json_t WithPathTile(json_t document, const TileCoordsXY& tile)
    {
        document["paths"] = json_t::array({ { { "from", json_t::array({ tile.x, tile.y }) }, { "to", json_t::array({ tile.x, tile.y }) } } });
        return document;
    }

    bool PainterPutsASupportOn(const TileCoordsXY& tile)
    {
        return CaptureSupportBases(tile, tile).contains({ tile.x, tile.y });
    }
} // namespace

// Monorail.cpp paints side-by-side supports under every tile of a station with a platform, whatever the tile's parity, so a
// raised station's off-parity tile over a path is refused (the middle station on (7, 20): x odd, y even).
TEST_F(ZooLayoutRides, RaisedStationOffParityTileOverAPathIsRefused)
{
    constexpr TileCoordsXY kMiddle{ 7, 20 };
    const auto built = build(WithPathTile(RaisedRun({ 6, 20 }, {}), kMiddle));
    ASSERT_FALSE(built.success()) << "the station's support stands on the path";
    EXPECT_EQ(built.errorPath, "$.rides[0].track.pieces[1]") << built.park.error;
    EXPECT_NE(built.park.error.find("path"), std::string::npos) << built.park.error;
    EXPECT_TRUE(PainterPutsASupportOn(kMiddle)) << "the painter puts a support on the station tile";
}

// The 5-tile turn's painter puts supports under sequences 0 and 6 only (Monorail.cpp); sequence 3 carries a wooden support
// in the track data, which a monorail never paints. A path under sequence 3 is no obstacle.
TEST_F(ZooLayoutRides, FiveTileTurnSequenceThreeOverAPathBuilds)
{
    TrackCursor cursor{ { TileCoordsXY{ 6, 20 }.toCoordsXY(), kRaisedZ * kCoordsZStep }, 2 };
    for (const auto piece : { TrackElemType::beginStation, TrackElemType::middleStation, TrackElemType::endStation })
        cursor = *NextTrackCursor(piece, cursor);
    const auto blocks = TrackPieceBlocks(TrackElemType::rightQuarterTurn5Tiles, cursor);
    ASSERT_EQ(blocks.size(), 7u);
    const auto sequenceThree = blocks[3].tile;
    for (const auto& block : blocks)
        ASSERT_TRUE(block.sequence == 3 || block.tile != sequenceThree) << "sequence 3 has its tile to itself";

    const auto built = build(WithPathTile(RaisedRun({ 6, 20 }, { "rightQuarterTurn5Tiles" }), sequenceThree));
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    EXPECT_FALSE(PainterPutsASupportOn(sequenceThree)) << "no support under sequence 3";
    EXPECT_TRUE(PainterPutsASupportOn(blocks[0].tile)) << "the capture sees the turn's own supports";
}

// A piece over a pen that clears the fence but not the zebras' headroom is refused by the headroom rule (D-2810), with its
// JSON path. The climb is cut to three pieces, so side B runs at ground + 32 into the pen at piece 10 (y 24): over the
// steel fence (24) but under a zebra and its headroom (32 + 16).
TEST_F(ZooLayoutRides, PieceUnderThePenHeadroomIsRefused)
{
    auto document = fixture();
    auto& pieces = document["rides"][0]["track"]["pieces"];
    pieces[8] = "up25ToFlat";
    pieces[9] = "flat";
    const auto built = build(document);
    ASSERT_FALSE(built.success());
    EXPECT_EQ(built.errorPath, "$.rides[0].track.pieces[10]") << built.park.error;
    EXPECT_NE(built.park.error.find("must pass overhead"), std::string::npos) << built.park.error;
    EXPECT_EQ(built.park.error.find("open a pen"), std::string::npos) << built.park.error;
}

// M30 S4: the Python planner's piece table (tools/zoo-layout/replica/monorail_pieces.json) is a hand transcription of the
// engine's track data. Every piece a layout track may use must match its TrackElementDescriptor: rotation, entry and exit
// heights, exit offset, and per sequence its tile offset, clearance and where the monorail paints a support (a station on
// every tile; otherwise the metal support only, on the parity tiles when it alternates), or the planner lays tracks the
// builder does not.
TEST_F(ZooLayoutRides, PythonPieceTableMatchesTrackData)
{
    using T = TrackElemType;
    const std::vector<std::pair<std::string, TrackElemType>> kLayoutPieces{
        { "flat", T::flat },
        { "beginStation", T::beginStation },
        { "middleStation", T::middleStation },
        { "endStation", T::endStation },
        { "flatToUp25", T::flatToUp25 },
        { "up25", T::up25 },
        { "up25ToFlat", T::up25ToFlat },
        { "flatToDown25", T::flatToDown25 },
        { "down25", T::down25 },
        { "down25ToFlat", T::down25ToFlat },
        { "leftQuarterTurn3Tiles", T::leftQuarterTurn3Tiles },
        { "rightQuarterTurn3Tiles", T::rightQuarterTurn3Tiles },
        { "leftQuarterTurn5Tiles", T::leftQuarterTurn5Tiles },
        { "rightQuarterTurn5Tiles", T::rightQuarterTurn5Tiles },
    };
    const auto table = Json::ReadFromFile(std::string(ZOO_SOURCE_DATA_DIR) + "/../../tools/zoo-layout/replica/monorail_pieces.json");
    const auto& pieces = table["pieces"];
    ASSERT_TRUE(pieces.is_object()) << "monorail_pieces.json has no pieces object";
    ASSERT_EQ(pieces.size(), kLayoutPieces.size()) << "the table covers exactly the pieces a layout track may use";
    for (const auto& [name, type] : kLayoutPieces)
    {
        SCOPED_TRACE(name);
        ASSERT_TRUE(pieces.contains(name)) << "missing from monorail_pieces.json";
        const auto& piece = pieces[name];
        const auto& ted = TrackMetadata::GetTrackElementDescriptor(type);
        EXPECT_EQ(piece["rotationBegin"].get<int32_t>(), ted.coordinates.rotationBegin);
        EXPECT_EQ(piece["rotationEnd"].get<int32_t>(), ted.coordinates.rotationEnd);
        EXPECT_EQ(piece["zBegin"].get<int32_t>(), ted.coordinates.zBegin);
        EXPECT_EQ(piece["zEnd"].get<int32_t>(), ted.coordinates.zEnd);
        EXPECT_EQ(piece["x"].get<int32_t>(), ted.coordinates.x);
        EXPECT_EQ(piece["y"].get<int32_t>(), ted.coordinates.y);
        const auto& sequences = piece["sequences"];
        ASSERT_EQ(sequences.size(), ted.sequenceData.numSequences);
        const bool isStation = type == T::beginStation || type == T::middleStation || type == T::endStation;
        for (uint8_t i = 0; i < ted.sequenceData.numSequences; i++)
        {
            SCOPED_TRACE("sequence " + std::to_string(i));
            const auto& sequence = ted.sequenceData.sequences[i];
            const auto& metal = sequence.metalSupports;
            const std::string support = isStation ? "always"
                : metal.place == MetalSupportPlace::none ? "none"
                : metal.alternates                       ? "parity"
                                                         : "always";
            EXPECT_EQ(sequences[i]["x"].get<int32_t>(), sequence.clearance.x);
            EXPECT_EQ(sequences[i]["y"].get<int32_t>(), sequence.clearance.y);
            EXPECT_EQ(sequences[i]["clearanceZ"].get<int32_t>(), sequence.clearance.clearanceZ);
            EXPECT_EQ(sequences[i]["support"].get<std::string>(), support);
        }
    }
}

// D-3793: a ride campaign names the layout's ride by its index in `rides[]`.
TEST_F(ZooLayoutRides, ARideCampaignAdvertisesTheLayoutsRide)
{
    auto document = fixture();
    document["finances"] = { { "cash", 5000.0 }, { "loan", 0.0 }, { "maxLoan", 0.0 } };
    document["marketing"] = json_t::array({ { { "type", "ride" }, { "weeks", 2 }, { "ride", 0 } } });
    const auto built = build(document);
    ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
    ASSERT_EQ(built.park.rides.size(), 1u);

    const auto* campaign = MarketingGetCampaign(ADVERTISING_CAMPAIGN_RIDE);
    ASSERT_NE(campaign, nullptr);
    EXPECT_EQ(campaign->rideId, built.park.rides.front());
}
