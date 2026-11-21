/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M22 step 2 (D-3203, D-3204, D-3212): every g1 image the upstream paint code draws for an open ride type is in the
// zoo's open base graphics (data/zoo/g1-open). Track, supports, floors, fences and the station's entrance and exit art
// come from fixed g1 slots, so this is the whole proof that open mode draws nothing it has no art for.
//
// For each open ride type the representative object is built facing each of the 4 directions with an entrance and an
// exit, then painted through the PaintCallRecorder (headless, nothing drawn) in each of the 4 view rotations, with the
// land under it lowered 0..12 land steps and set to every surface slope (supports repeat per step, so the id set
// saturates: the ids up to 10 steps equal those up to 12). The station object's entrance and exit images are copies of
// g1 slots ($G1[22664..22679] for rct2.station.plain) made at load, so they map back to those slots.
//
// With ZOO_WRITE_PAINT_TRUTH=<path> the test writes, per g1 id, every distinct paint point and bounding box it was
// drawn with (relative to the tile and the image's own z): the ground truth the art guards check against.

#include "MonorailPaintTruth.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/GameState.h>
#include <openrct2/SpriteIds.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/ride/TrackData.h>
#include <openrct2/ride/ted/TrackElementDescriptor.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/object/StationObject.h>
#include <openrct2/object/ObjectLimits.h>
#include <openrct2/object/TerrainEdgeObject.h>
#include <openrct2/opendata/BaseGraphics.h>
#include <openrct2/paint/Paint.h>
#include <openrct2/paint/PaintCallRecorder.h>
#include <openrct2/paint/tile_element/Paint.TileElement.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/Slope.h>
#include <openrct2/world/tile_element/TrackElement.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/rides/OpenTrackSet.h>
#include <algorithm>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint8_t kLandHeight = 40; // base height units: 12 land steps (24 units) still leave land above sea level
    constexpr int32_t kLandStepZ = 16;
    constexpr int32_t kMaxLandSteps = 12;
    constexpr int32_t kSaturationSteps = 10;
    constexpr std::string_view kPlainStation = "rct2.station.plain";
    constexpr uint32_t kPlainStationG1 = 22664; // rct2.station.plain: images $G1[22664..22679] after its preview
    constexpr uint32_t kStationEntranceImages = 16;

    // Every surface slope the land tool makes: the 14 raised-corner shapes and the 4 steep diagonals.
    const std::vector<uint8_t>& SurfaceSlopes()
    {
        static const std::vector<uint8_t> slopes = [] {
            std::vector<uint8_t> out;
            for (uint8_t s = 0; s < kTileSlopeRaisedCornersMask; s++)
                out.push_back(s);
            for (uint8_t s : { kTileSlopeWCornerDown, kTileSlopeSCornerDown, kTileSlopeECornerDown, kTileSlopeNCornerDown })
                out.push_back(static_cast<uint8_t>(kTileSlopeDiagonalFlag | s));
            return out;
        }();
        return slopes;
    }

    struct OpenRide
    {
        ride_type_t type;
        std::string_view object;         // the zoo's object for the type
        std::string_view fallbackObject; // RCT2's, so the paint can be checked before the zoo object exists
        TrackElemType piece;
    };
    constexpr OpenRide kCarousel{ RIDE_TYPE_MERRY_GO_ROUND, "zoo.ride.carousel", "rct2.ride.mgr1",
                                  TrackElemType::flatTrack3x3 };

    // One painted g1 image: where it was drawn relative to its tile and its own z.
    struct PaintPoint
    {
        uint8_t rotation;
        int32_t x, y;           // paint point, tile-relative
        int32_t bx, by, bz;     // bounding box offset (bz relative to the image's z)
        int32_t lx, ly, lz;     // bounding box length
        bool support;
        auto operator<=>(const PaintPoint&) const = default;
    };

    struct Coverage
    {
        // g1 id -> the land step counts it was painted at and its distinct paint points.
        std::map<uint32_t, std::set<int32_t>> steps;
        std::map<uint32_t, std::set<PaintPoint>> points;

        std::set<uint32_t> idsUpTo(int32_t landSteps) const
        {
            std::set<uint32_t> out;
            for (const auto& [id, at] : steps)
                if (!at.empty() && *at.begin() <= landSteps)
                    out.insert(id);
            return out;
        }
    };

    // The 3x3 area a flat ride covers around its centre, plus the ring its entrance and exit stand on.
    constexpr int32_t kRideRadius = 2;
} // namespace

class ZooOpenTrackCoverage : public ZooTestFixture
{
protected:
    // Objects loaded with graphics on get real image ids past g1 (in no-graphics mode every object image index wraps
    // from kImageIndexUndefined into g1's range, and stations skip their entrances), so an id under SPR_G2_BEGIN is a
    // g1 slot the paint code named.
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        gOpenRCT2NoGraphics = false;
        context->GetObjectManager().UnloadAll();
    }
    void TearDown() override
    {
        gOpenRCT2NoGraphics = true;
        ZooTestFixture::TearDown();
    }

    struct Built
    {
        std::vector<TileCoordsXY> centres;
        std::vector<RideId> rides;
    };

    // One ride of `object` per direction, spaced along x, each with an entrance on its -y side and an exit on its +y.
    Built build(const OpenRide& ride, std::string_view object)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(32, 12).flatLand(kLandHeight).ownAll().loadObject(ScriptedParkBuilder::kDefaultSpecies);
        builder.openArtOnly(true); // D-3471: the zoo carousel and monorail exist only in open-art parks
        Built built;
        for (Direction d = 0; d < kNumOrthogonalDirections; d++)
        {
            const TileCoordsXY centre{ 4 + 6 * d, 5 };
            const auto z = MapGetSurfaceElementAt(centre)->getBaseZ();
            builder.ride(object)
                .track(ride.piece, centre, d, z)
                .rideEntrance({ centre.x, centre.y - 2 })
                .rideExit({ centre.x, centre.y + 2 });
            built.centres.push_back(centre);
        }
        auto result = builder.finish();
        EXPECT_TRUE(result.success) << result.error;
        built.rides = result.rides;
        return built;
    }

    // Lowers the land under every built ride `steps` land steps below its track and gives it `slope`.
    static void reshapeLand(const Built& built, int32_t trackZ, int32_t steps, uint8_t slope)
    {
        for (const auto& centre : built.centres)
            for (int32_t y = centre.y - kRideRadius; y <= centre.y + kRideRadius; y++)
                for (int32_t x = centre.x - kRideRadius; x <= centre.x + kRideRadius; x++)
                {
                    auto* surface = MapGetSurfaceElementAt(TileCoordsXY{ x, y });
                    ASSERT_NE(surface, nullptr);
                    const int32_t raise = (slope & kTileSlopeDiagonalFlag) ? 2 * kLandStepZ
                                                                          : (slope != 0 ? kLandStepZ : 0);
                    // The highest corner stays at or under the track: a support needs room to stand.
                    const int32_t baseZ = std::max(kLandStepZ, trackZ - steps * kLandStepZ - raise);
                    surface->setBaseZ(baseZ);
                    surface->setClearanceZ(baseZ + raise);
                    surface->setSlope(slope);
                }
    }

    // Paints every tile around the built rides in `rotation` and folds the g1 images into `coverage`.
    static void paint(
        const Built& built, uint8_t rotation, int32_t steps, const StationObject* station, Coverage& coverage)
    {
        auto session = std::make_unique<PaintSession>();
        session->rt.y = -100000;
        session->rt.height = 200000;
        session->rt.width = 200000;
        session->CurrentRotation = rotation;
        session->QuadrantBackIndex = std::numeric_limits<uint32_t>::max();
        PaintCallRecorder recorder;
        session->Recorder = &recorder;
        for (const auto& centre : built.centres)
            for (int32_t y = centre.y - kRideRadius; y <= centre.y + kRideRadius; y++)
                for (int32_t x = centre.x - kRideRadius; x <= centre.x + kRideRadius; x++)
                    TileElementPaintSetup(*session, TileCoordsXY{ x, y }.toCoordsXY());

        for (const auto& call : recorder.calls())
        {
            uint32_t id = call.imageIndex;
            if (station != nullptr && id >= station->entranceBackIndex
                && id < station->entranceBackIndex + kStationEntranceImages)
                id = kPlainStationG1 + (id - station->entranceBackIndex);
            else if (id >= SPR_G2_BEGIN)
                continue; // object images (the ride's own, terrain objects) and G2: not g1 slots
            coverage.steps[id].insert(steps);
            coverage.points[id].insert(
                { rotation, call.offset.x, call.offset.y, call.boundOffset.x, call.boundOffset.y,
                  call.boundOffset.z - call.z, call.boundLength.x, call.boundLength.y, call.boundLength.z,
                  call.source == PaintCallSource::supports });
        }
    }

    static Coverage cover(const Built& built, const StationObject* station)
    {
        Coverage coverage;
        const auto trackZ = MapGetSurfaceElementAt(built.centres.front())->getBaseZ();
        for (int32_t steps = 0; steps <= kMaxLandSteps; steps++)
            for (const auto slope : SurfaceSlopes())
            {
                if (steps == 0 && slope != 0)
                    continue; // land never rises into the ride
                reshapeLand(built, trackZ, steps, slope);
                for (uint8_t rotation = 0; rotation < kNumOrthogonalDirections; rotation++)
                    paint(built, rotation, steps, station, coverage);
            }
        reshapeLand(built, trackZ, 0, 0);
        return coverage;
    }

    static void writeTruth(const OpenRide& ride, const Coverage& coverage)
    {
        const char* path = std::getenv("ZOO_WRITE_PAINT_TRUTH");
        if (path == nullptr)
            return;
        std::ofstream out(path);
        out << "{\n  \"rideType\": " << static_cast<int>(ride.type) << ",\n  \"g1\": {";
        bool firstId = true;
        for (const auto& [id, points] : coverage.points)
        {
            out << (firstId ? "\n" : ",\n") << "    \"" << id << "\": [";
            firstId = false;
            bool first = true;
            for (const auto& p : points)
            {
                out << (first ? "" : ", ") << "{\"rotation\": " << int(p.rotation) << ", \"paint\": [" << p.x << ", "
                    << p.y << "], \"boundOffset\": [" << p.bx << ", " << p.by << ", " << p.bz << "], \"boundLength\": ["
                    << p.lx << ", " << p.ly << ", " << p.lz << "], \"support\": " << (p.support ? "true" : "false")
                    << "}";
                first = false;
            }
            out << "]";
        }
        out << "\n  }\n}\n";
    }
};

TEST_F(ZooOpenTrackCoverage, TheCarouselAndTheMonorailAreTheOpenTypesInM22b)
{
    ASSERT_EQ(OpenTrackRideTypes().size(), 2u);
    EXPECT_TRUE(IsOpenTrackRideType(RIDE_TYPE_MERRY_GO_ROUND));
    EXPECT_TRUE(IsOpenTrackRideType(RIDE_TYPE_MONORAIL));
    EXPECT_FALSE(IsOpenTrackRideType(RIDE_TYPE_MINIATURE_RAILWAY));
    EXPECT_TRUE(IsOpenTrackPieceAllowed(RIDE_TYPE_MERRY_GO_ROUND, TrackElemType::flatTrack3x3));
    EXPECT_FALSE(IsOpenTrackPieceAllowed(RIDE_TYPE_MERRY_GO_ROUND, TrackElemType::flat));
    // The monorail offers exactly its twelve D-3202 pieces (EveryG1ImageTheMonorailPaintsIsOpen covers their art).
    EXPECT_EQ(OpenTrackPieces(RIDE_TYPE_MONORAIL).size(), 12u);
    EXPECT_TRUE(IsOpenTrackPieceAllowed(RIDE_TYPE_MONORAIL, TrackElemType::flat));
    EXPECT_TRUE(IsOpenTrackPieceAllowed(RIDE_TYPE_MONORAIL, TrackElemType::rightQuarterTurn3Tiles));
    EXPECT_FALSE(IsOpenTrackPieceAllowed(RIDE_TYPE_MONORAIL, TrackElemType::sBendLeft));
    EXPECT_FALSE(IsOpenTrackPieceAllowed(RIDE_TYPE_MONORAIL, TrackElemType::leftQuarterTurn5Tiles));
}

TEST_F(ZooOpenTrackCoverage, EveryG1ImageTheCarouselPaintsIsOpen)
{
    const auto& ride = kCarousel;
    ASSERT_TRUE(IsOpenTrackRideType(ride.type));
    auto& repository = context->GetObjectRepository();
    const auto object = repository.FindObject(ride.object) != nullptr ? ride.object : ride.fallbackObject;
    if (repository.FindObject(object) == nullptr)
        GTEST_SKIP() << "neither " << ride.object << " nor " << ride.fallbackObject << " is installed";

    const auto built = build(ride, object);
    ASSERT_EQ(built.rides.size(), kNumOrthogonalDirections);
    const auto* station = GetRide(built.rides.front())->getStationObject();
    ASSERT_NE(station, nullptr);
    ASSERT_EQ(station->GetIdentifier(), kPlainStation) << "the entrance mapping is for the plain station's g1 slots";

    const auto coverage = cover(built, station);
    ASSERT_FALSE(coverage.steps.empty());
    EXPECT_EQ(coverage.idsUpTo(kSaturationSteps), coverage.idsUpTo(kMaxLandSteps))
        << "supports repeat per land step: more steps must add no new image";
    writeTruth(ride, coverage);

    const auto graphics = std::make_shared<const OpenData::OpenBaseGraphics>(
        OpenData::LoadOpenBaseGraphics(std::string(ZOO_SOURCE_DATA_DIR) + "/g1-open"));
    OpenData::InstallOpenBaseGraphics(graphics);
    std::vector<uint32_t> missing;
    for (const auto& [id, steps] : coverage.steps)
        if (!OpenData::IsOpenG1(id))
            missing.push_back(id);
    OpenData::ClearOpenBaseGraphics();

    std::ostringstream list;
    for (const auto id : missing)
        list << id << ' ';
    EXPECT_TRUE(missing.empty()) << missing.size() << " of " << coverage.steps.size()
                                 << " painted g1 images have no open art: " << list.str();
}

// ---------------------------------------------------------------------------------------------------------------------
// M22b step 12: the monorail. Every piece of the D-3202 set, each way round, with stations beside an entrance and an
// exit, on land lowered 0..12 steps and set to every surface slope, painted in the 4 view rotations. Red until the open
// art covers every id it paints; the missing ids are printed by kind.
// ---------------------------------------------------------------------------------------------------------------------

namespace
{
    constexpr std::string_view kMonorailObject = "zoo.ride.monorail";
    constexpr std::string_view kMonorailFallback = "rct2.ride.mono1";
    constexpr int32_t kTrackLift = 6 * kLandStepZ; // the track floats this far over the starting land
    constexpr int32_t kCell = 9;                   // tiles between piece origins
    constexpr int32_t kMonorailTrackFirstG1 = 23231; // SPR_MONORAIL_FLAT_SW_NE
    constexpr int32_t kMonorailTrackLastG1 = 23340;  // SPR_MONORAIL_DIAG_25_DEG_UP_S_N

    // The path's points are about a unit apart on straights and a few on turns; a midpoint within this reach of one is
    // where the path leaves the tile.
    constexpr int32_t kEdgeReach = 3;
    // The tile corner session.SpritePosition names for each view rotation (Paint.TileElement.cpp PaintTileElements):
    // the corner at the top of the screen, from which every image's offset is projected.
    constexpr std::array<CoordsXY, 4> kViewTopCorner = { { { 0, 0 }, { 32, 0 }, { 32, 32 }, { 0, 32 } } };
    constexpr std::array<std::pair<int32_t, int32_t>, 4> kEdgeMidpoints = { { { 16, 0 }, { 32, 16 }, { 16, 32 }, { 0, 16 } } };

    struct MonoPiece
    {
        TrackElemType piece;
        std::string_view name;
        bool isStation;
    };
    constexpr std::array<MonoPiece, 12> kMonoPieces = { {
        { TrackElemType::beginStation, "beginStation", true },
        { TrackElemType::middleStation, "middleStation", true },
        { TrackElemType::endStation, "endStation", true },
        { TrackElemType::flat, "flat", false },
        { TrackElemType::leftQuarterTurn3Tiles, "leftQuarterTurn3Tiles", false },
        { TrackElemType::rightQuarterTurn3Tiles, "rightQuarterTurn3Tiles", false },
        { TrackElemType::flatToUp25, "flatToUp25", false },
        { TrackElemType::up25, "up25", false },
        { TrackElemType::up25ToFlat, "up25ToFlat", false },
        { TrackElemType::flatToDown25, "flatToDown25", false },
        { TrackElemType::down25, "down25", false },
        { TrackElemType::down25ToFlat, "down25ToFlat", false },
    } };

    // The station variants (TrackPaintUtilDrawStationImpl): a station three tiles long, which the engine numbers begin,
    // middle and end itself, with its entrance (one side) and exit (the other) beside these tiles. A side is fenced
    // unless the ride's entrance or exit is the tile beside it (TrackPaintUtilHasFence), so across these every tile
    // meets every fence state: both open, one open either side, and fenced both sides.
    constexpr int32_t kStationLength = 3;
    constexpr std::array<std::pair<int32_t, int32_t>, 7> kStationDoors = { {
        { 0, 0 }, { 1, 1 }, { 2, 2 }, { 0, 2 }, { 2, 0 }, { 0, 1 }, { 1, 0 } } };

    // One tile a placed piece paints: its track blocks and, for a station, the entrance and exit beside it.
    struct PieceTile
    {
        TileCoordsXY tile;
        uint8_t sequence;
        bool isEntranceOrExit;
    };

    struct Placement
    {
        size_t pieceIndex;
        Direction direction;
        TileCoordsXY origin;
        int32_t z;
        std::vector<PieceTile> tiles;
    };

    struct MonorailMap
    {
        std::vector<Placement> placements;
        std::map<std::pair<int32_t, int32_t>, std::pair<size_t, size_t>> byTile; // tile -> (placement, tile index)
    };

    using UseMap = std::map<uint32_t, std::map<decltype(PaintUse{}.key()), PaintUse>>;

    std::string Ranges(const std::set<uint32_t>& ids)
    {
        std::ostringstream out;
        for (auto it = ids.begin(); it != ids.end();)
        {
            auto last = it;
            for (auto next = std::next(it); next != ids.end() && *next == *last + 1; ++next)
                last = next;
            out << (it == ids.begin() ? "" : ", ") << *it;
            if (*last != *it)
                out << "-" << *last;
            it = std::next(last);
        }
        return out.str();
    }

    void WriteScreens(std::ostream& out, const std::vector<Screen>& points)
    {
        out << "[";
        for (size_t i = 0; i < points.size(); i++)
            out << (i == 0 ? "" : ", ") << "[" << points[i].x << ", " << points[i].y << "]";
        out << "]";
    }

    void WriteTriple(std::ostream& out, const CoordsXYZ& c)
    {
        out << "[" << c.x << ", " << c.y << ", " << c.z << "]";
    }

    // Keys alphabetical, like json.dumps(sort_keys=True), so a rerun is a no-op diff.
    void WriteUse(std::ostream& out, const PaintUse& u)
    {
        const auto name = std::ranges::find(kMonoPieces, u.piece, &MonoPiece::piece)->name;
        out << "{\"anchor\": [" << u.anchor.x << ", " << u.anchor.y << "], \"boundLength\": ";
        WriteTriple(out, u.boundLength);
        out << ", \"boundOffset\": ";
        WriteTriple(out, u.boundOffset);
        out << ", \"direction\": " << int(u.direction) << ", \"ends\": ";
        WriteScreens(out, u.ends);
        out << ", \"kind\": \"" << PaintKindName(u.kind) << "\", \"landSteps\": " << u.landSteps << ", \"paint\": ";
        WriteTriple(out, u.paint);
        out << ", \"piece\": \"" << name << "\", \"rail\": ";
        WriteScreens(out, u.rail);
        out << ", \"rotation\": " << int(u.rotation) << ", \"sequence\": " << int(u.sequence) << ", \"slope\": " << u.slope
            << ", \"surface\": ";
        WriteScreens(out, u.surface);
        out << "}";
    }
} // namespace

// The elements of one tile in base height order, as TileElementInsert keeps them.
static void SortTileByBaseZ(const TileCoordsXY& tile)
{
    auto* first = MapGetFirstElementAt(tile);
    std::vector<TileElement> elements;
    for (auto* e = first;; e++)
    {
        elements.push_back(*e);
        if (e->isLastForTile())
            break;
    }
    std::ranges::stable_sort(elements, {}, [](const TileElement& e) { return e.getBaseZ(); });
    for (size_t i = 0; i < elements.size(); i++)
    {
        first[i] = elements[i];
        first[i].setLastForTile(i + 1 == elements.size());
    }
}

class ZooMonorailCoverage : public ZooOpenTrackCoverage
{
protected:
    MonorailMap layout;   // one ride per piece and direction, swept over the land
    MonorailMap stations; // the station variants, on flat land
    std::vector<std::vector<PathPoint>> paths; // [pieceIndex * 4 + direction]
    int32_t vehicleZOffset{};

    // One ride per piece and direction, each in its own cell, so the tiles around a piece belong to it alone.
    void buildMonorail(std::string_view object)
    {
        const auto cols = static_cast<int32_t>(kMonoPieces.size());
        // The monorail may stand 8 steps over land; the coverage goes to 12 and the land is lowered after the build.
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(std::max<int32_t>(kCell * cols, kCell * static_cast<int32_t>(kStationDoors.size())) + 4, kCell * 8 + 4).flatLand(kLandHeight).ownAll().loadObject(ScriptedParkBuilder::kDefaultSpecies);
        builder.openArtOnly(true); // D-3471
        gameState().cheats.disableSupportLimits = true; // after map(), which resets the cheats
        const auto groundZ = kLandHeight * kCoordsZStep;
        for (size_t pieceIndex = 0; pieceIndex < kMonoPieces.size(); pieceIndex++)
        {
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            {
                const auto& ted = TrackMetadata::GetTrackElementDescriptor(kMonoPieces[pieceIndex].piece);
                // A piece that starts at half height (the 25 degree slopes) is placed 8 units up.
                const int32_t halfStep = ted.flags.has(TrackMetadata::TrackElementFlag::startsAtHalfHeight) ? 8 : 0;
                Placement placed{ pieceIndex, d, { 5 + kCell * static_cast<int32_t>(pieceIndex), 5 + kCell * d },
                                  groundZ + kTrackLift + halfStep, {} };
                for (uint8_t seq = 0; seq < ted.sequenceData.numSequences; seq++)
                {
                    const auto& block = ted.sequenceData.sequences[seq].clearance;
                    const auto offset = CoordsXY{ block.x, block.y }.rotate(d);
                    placed.tiles.push_back({ TileCoordsXY(placed.origin.toCoordsXY() + offset), seq, false });
                }
                builder.ride(object).track(kMonoPieces[pieceIndex].piece, placed.origin, d, placed.z);
                if (kMonoPieces[pieceIndex].isStation)
                {
                    // Beside the station, off the track's axis: sides are +-y for directions 0 and 2, +-x for 1 and 3.
                    const TileCoordsXY side = (d & 1) ? TileCoordsXY{ 1, 0 } : TileCoordsXY{ 0, 1 };
                    const TileCoordsXY entrance{ placed.origin.x - side.x, placed.origin.y - side.y };
                    const TileCoordsXY exit{ placed.origin.x + side.x, placed.origin.y + side.y };
                    builder.rideEntrance(entrance).rideExit(exit);
                    placed.tiles.push_back({ entrance, 0, true });
                    placed.tiles.push_back({ exit, 0, true });
                }
                layout.placements.push_back(std::move(placed));
            }
        }
        struct StationRun
        {
            Direction direction;
            std::array<TileCoordsXY, kStationLength> tiles;
            TileCoordsXY entrance, exit;
            size_t entranceAt, exitAt;
        };
        std::vector<StationRun> runs;
        const std::array<TrackElemType, kStationLength> run = { TrackElemType::middleStation, TrackElemType::middleStation,
                                                                TrackElemType::middleStation };
        for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            for (size_t k = 0; k < kStationDoors.size(); k++)
            {
                StationRun station{ d, {}, {}, {}, static_cast<size_t>(kStationDoors[k].first),
                                    static_cast<size_t>(kStationDoors[k].second) };
                const TileCoordsXY start{ 5 + kCell * static_cast<int32_t>(k), 5 + kCell * (4 + d) };
                const auto step = TileCoordsXY(CoordsXY{ CoordsDirectionDelta[d] });
                for (int32_t i = 0; i < kStationLength; i++)
                    station.tiles[i] = { start.x + step.x * i, start.y + step.y * i };
                const TileCoordsXY side = (d & 1) ? TileCoordsXY{ 1, 0 } : TileCoordsXY{ 0, 1 };
                const auto& in = station.tiles[station.entranceAt];
                const auto& out = station.tiles[station.exitAt];
                station.entrance = { in.x - side.x, in.y - side.y };
                station.exit = { out.x + side.x, out.y + side.y };
                builder.ride(object).trackRun(run, start, d, groundZ + kTrackLift).rideEntrance(station.entrance).rideExit(station.exit);
                runs.push_back(station);
            }
        auto result = builder.finish();
        gameState().cheats.disableSupportLimits = false;
        ASSERT_TRUE(result.success) << result.error;
        // Each tile is labelled with the piece the engine made it (a lone station tile is an end station).
        for (auto& placement : layout.placements)
            ASSERT_NO_FATAL_FAILURE(relabel(placement));
        for (const auto& station : runs)
            for (size_t i = 0; i < station.tiles.size(); i++)
            {
                Placement placed{ 0, station.direction, station.tiles[i], groundZ + kTrackLift, { { station.tiles[i], 0, false } } };
                if (station.entranceAt == i)
                    placed.tiles.push_back({ station.entrance, 0, true });
                if (station.exitAt == i)
                    placed.tiles.push_back({ station.exit, 0, true });
                ASSERT_NO_FATAL_FAILURE(relabel(placed));
                stations.placements.push_back(std::move(placed));
            }
        for (auto* map : { &layout, &stations })
            for (size_t p = 0; p < map->placements.size(); p++)
                for (size_t t = 0; t < map->placements[p].tiles.size(); t++)
                {
                    const auto& tile = map->placements[p].tiles[t].tile;
                    map->byTile[{ tile.x, tile.y }] = { p, t };
                }
        vehicleZOffset = GetRideTypeDescriptor(RIDE_TYPE_MONORAIL).Heights.VehicleZOffset;
        for (const auto& mono : kMonoPieces)
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
                paths.push_back(EnginePath(mono.piece, d, vehicleZOffset));
    }

    // The track element on a station tile.
    static TrackElement* StationElementAt(const TileCoordsXY& tile)
    {
        for (auto* e = MapGetFirstElementAt(tile); e != nullptr; e++)
        {
            if (auto* track = e->asTrack(); track != nullptr)
                return track;
            if (e->isLastForTile())
                break;
        }
        return nullptr;
    }

    // A station placement takes the piece the engine numbered its tile.
    static void relabel(Placement& placement)
    {
        if (!kMonoPieces[placement.pieceIndex].isStation)
            return;
        const auto* track = StationElementAt(placement.origin);
        ASSERT_NE(track, nullptr) << "no track on station tile " << placement.origin.x << "," << placement.origin.y;
        const auto found = std::ranges::find(kMonoPieces, track->getTrackType(), &MonoPiece::piece);
        ASSERT_NE(found, kMonoPieces.end());
        placement.pieceIndex = static_cast<size_t>(found - kMonoPieces.begin());
        placement.direction = track->getDirection();
    }

    // The station light as the paint code reads it (TrackElement::hasGreenLight), on every station tile.
    void setStationLights(bool green)
    {
        for (const auto& placement : stations.placements)
            StationElementAt(placement.origin)->setHasGreenLight(green);
    }

    void reshape(int32_t steps, uint8_t slope)
    {
        for (const auto& [xy, owner] : layout.byTile)
        {
            const auto& placement = layout.placements[owner.first];
            auto* surface = MapGetSurfaceElementAt(TileCoordsXY{ xy.first, xy.second });
            ASSERT_NE(surface, nullptr);
            const int32_t raise = (slope & kTileSlopeDiagonalFlag) ? 2 * kLandStepZ : (slope != 0 ? kLandStepZ : 0);
            const int32_t baseZ = std::max(kLandStepZ, placement.z - steps * kLandStepZ - raise);
            surface->setBaseZ(baseZ);
            surface->setClearanceZ(baseZ + raise);
            surface->setSlope(slope);
        }
    }

    static ScreenCoordsXY Project(uint8_t rotation, const CoordsXYZ& world)
    {
        return Translate3DTo2DWithZ(rotation, world);
    }

    // Folds one painted call into `uses`, with the engine's own screen math.
    void record(
        const MonorailMap& map, const PaintCall& call, uint32_t id, PaintKind kind, uint8_t rotation, int32_t steps,
        UseMap& uses) const
    {
        const auto tileXY = TileCoordsXY(call.tile);
        const auto owner = map.byTile.at({ tileXY.x, tileXY.y });
        const auto& placement = map.placements[owner.first];
        const auto& pieceTile = placement.tiles[owner.second];
        const auto& path = paths[placement.pieceIndex * 4 + placement.direction];
        const auto* surface = MapGetSurfaceElementAt(tileXY);

        PaintUse use;
        use.kind = kind;
        use.piece = kMonoPieces[placement.pieceIndex].piece;
        use.direction = placement.direction;
        use.sequence = pieceTile.sequence;
        use.rotation = rotation;
        use.paint = { call.offset.x, call.offset.y, call.z - placement.z };
        use.boundOffset = { call.boundOffset.x, call.boundOffset.y, call.boundOffset.z - placement.z };
        use.boundLength = call.boundLength;
        // Paint.cpp: the offset is turned by the swapped view rotation, then projected from session.SpritePosition,
        // the tile's corner at the top of the screen for this rotation (Paint.TileElement.cpp), not its (0, 0) corner.
        const auto swapped = DirectionFlipXAxis(rotation);
        const CoordsXY spritePosition = call.tile + kViewTopCorner[rotation & 3];
        const CoordsXYZ anchorWorld{ CoordsXY{ call.offset.x, call.offset.y }.rotate(swapped) + spritePosition, call.z };
        const auto anchor = Project(rotation, anchorWorld);
        const auto tileRef = Project(rotation, { spritePosition.x, spritePosition.y, placement.z });
        use.anchor = { anchor.x - tileRef.x, anchor.y - tileRef.y };
        const auto rel = [&](const CoordsXYZ& world) {
            const auto p = Project(rotation, world);
            return Screen{ p.x - anchor.x, p.y - anchor.y };
        };

        // The car's path on this tile, and where it crosses the tile's edges.
        const auto originXY = placement.origin.toCoordsXY();
        const int32_t tx = tileXY.x - placement.origin.x, ty = tileXY.y - placement.origin.y;
        if (!pieceTile.isEntranceOrExit)
        {
            for (const auto& p : path)
                if (p.x >= tx * 32 && p.x < tx * 32 + 32 && p.y >= ty * 32 && p.y < ty * 32 + 32)
                    use.rail.push_back(rel({ originXY.x + p.x, originXY.y + p.y, placement.z + p.z }));
            // Where the path meets the tile's edges: each edge midpoint a path point on this tile stands within
            // kEdgeReach of, at that point's height.
            std::vector<std::pair<int32_t, int32_t>> midEnds, crossings;
            for (const auto& mid : kEdgeMidpoints)
            {
                const PathPoint* nearest = nullptr;
                int32_t best = kEdgeReach * kEdgeReach + 1;
                for (const auto& p : path)
                {
                    const int32_t dx = p.x - (tx * 32 + mid.first), dy = p.y - (ty * 32 + mid.second);
                    if (dx * dx + dy * dy < best)
                    {
                        best = dx * dx + dy * dy;
                        nearest = &p;
                    }
                }
                if (nearest != nullptr)
                {
                    use.ends.push_back(rel({ originXY.x + tx * 32 + mid.first, originXY.y + ty * 32 + mid.second,
                                             placement.z + nearest->z }));
                    midEnds.push_back({ tx * 32 + mid.first, ty * 32 + mid.second });
                }
            }
            // Where the path crosses an edge away from those midpoints (inside a multi-tile piece, such as a turn's
            // tile joins): interpolated between the two path points either side, rounded half up.
            for (size_t i = 0; i + 1 < path.size(); i++)
            {
                const auto& a = path[i];
                const auto& b = path[i + 1];
                for (const auto& [axis, edge] : { std::pair{ 0, tx * 32 }, std::pair{ 0, tx * 32 + 32 },
                                                  std::pair{ 1, ty * 32 }, std::pair{ 1, ty * 32 + 32 } })
                {
                    const double ea = (axis == 0 ? a.x : a.y) - edge, eb = (axis == 0 ? b.x : b.y) - edge;
                    if (ea * eb > 0 || ea == eb)
                        continue;
                    const double t = ea / (ea - eb);
                    const double x = a.x + t * (b.x - a.x), y = a.y + t * (b.y - a.y), z = a.z + t * (b.z - a.z);
                    const double along = axis == 0 ? y - ty * 32 : x - tx * 32;
                    if (along < 0 || along > 32)
                        continue;
                    const int32_t ix = static_cast<int32_t>(std::floor(x + 0.5));
                    const int32_t iy = static_cast<int32_t>(std::floor(y + 0.5));
                    const bool nearMid = std::any_of(midEnds.begin(), midEnds.end(), [&](const auto& m) {
                        const int32_t dx = ix - m.first, dy = iy - m.second;
                        return dx * dx + dy * dy <= kEdgeReach * kEdgeReach;
                    });
                    const bool seen = std::any_of(crossings.begin(), crossings.end(), [&](const auto& c) {
                        return c.first == ix && c.second == iy;
                    });
                    if (nearMid || seen)
                        continue;
                    crossings.push_back({ ix, iy });
                    use.ends.push_back(rel({ originXY.x + ix, originXY.y + iy,
                                             placement.z + static_cast<int32_t>(std::floor(z + 0.5)) }));
                }
            }
        }
        // The land corners in screen order (top, right, bottom, left of the tile's diamond in this view), each at the
        // height the engine gives that world corner.
        const auto z = GetSlopeCornerHeights(surface->getBaseZ(), surface->getSlope());
        const CoordsXY tile = call.tile;
        const std::array<CoordsXYZ, 4> corners = { { { tile.x + 32, tile.y + 32, z.north },
                                                     { tile.x + 32, tile.y, z.east },
                                                     { tile.x, tile.y, z.south },
                                                     { tile.x, tile.y + 32, z.west } } };
        const auto flat = [&](const CoordsXYZ& c) { return Project(rotation, { c.x, c.y, 0 }); };
        const auto pick = [&](auto better) {
            return *std::min_element(corners.begin(), corners.end(), [&](const auto& a, const auto& b) {
                return better(flat(a), flat(b));
            });
        };
        use.surface = { rel(pick([](auto a, auto b) { return a.y < b.y; })), rel(pick([](auto a, auto b) { return a.x > b.x; })),
                        rel(pick([](auto a, auto b) { return a.y > b.y; })), rel(pick([](auto a, auto b) { return a.x < b.x; })) };
        if (kind == PaintKind::support)
        {
            use.landSteps = steps;
            use.slope = surface->getSlope();
        }
        uses[id].emplace(use.key(), std::move(use));
    }

    // Paints every placed tile in `rotation`. Entrance images are copies of g1 slots made at load, mapped back here.
    void paintMonorail(
        const MonorailMap& map, uint8_t rotation, int32_t steps, const StationObject* station, UseMap& uses) const
    {
        auto session = std::make_unique<PaintSession>();
        session->rt.y = -100000;
        session->rt.height = 200000;
        session->rt.width = 200000;
        session->CurrentRotation = rotation;
        session->QuadrantBackIndex = std::numeric_limits<uint32_t>::max();
        PaintCallRecorder recorder;
        session->Recorder = &recorder;
        for (const auto& [xy, owner] : map.byTile)
            TileElementPaintSetup(*session, TileCoordsXY{ xy.first, xy.second }.toCoordsXY());
        for (const auto& call : recorder.calls())
        {
            uint32_t id = call.imageIndex;
            auto kind = PaintKind::track;
            const auto tileXY = TileCoordsXY(call.tile);
            const auto owner = map.byTile.at({ tileXY.x, tileXY.y });
            const auto& placement = map.placements[owner.first];
            if (station != nullptr && id >= station->entranceBackIndex
                && id < station->entranceBackIndex + kStationEntranceImages)
            {
                id = kPlainStationG1 + (id - station->entranceBackIndex);
                kind = PaintKind::entrance;
            }
            else if (id >= SPR_G2_BEGIN)
                continue;
            else if (placement.tiles[owner.second].isEntranceOrExit)
                kind = PaintKind::entrance;
            else if (call.source == PaintCallSource::supports)
                kind = PaintKind::support;
            else if (kMonoPieces[placement.pieceIndex].isStation && (id < kMonorailTrackFirstG1 || id > kMonorailTrackLastG1))
                kind = PaintKind::station;
            record(map, call, id, kind, rotation, steps, uses);
        }
    }

    UseMap coverMonorail(const StationObject* station)
    {
        UseMap uses;
        for (int32_t steps = 0; steps <= kMaxLandSteps; steps++)
            for (const auto slope : SurfaceSlopes())
            {
                if (steps == 0 && slope != 0)
                    continue;
                reshape(steps, slope);
                for (uint8_t rotation = 0; rotation < kNumOrthogonalDirections; rotation++)
                    paintMonorail(layout, rotation, steps, station, uses);
            }
        reshape(0, 0);
        // The station variants, with the light red and then green (the land under a station adds nothing new: its
        // supports are the ones the sweep above paints).
        for (const bool green : { false, true })
        {
            setStationLights(green);
            for (uint8_t rotation = 0; rotation < kNumOrthogonalDirections; rotation++)
                paintMonorail(stations, rotation, 0, station, uses);
        }
        setStationLights(false);
        return uses;
    }

    void writeTruth(const UseMap& uses) const
    {
        const char* dir = std::getenv("ZOO_WRITE_PAINT_TRUTH_DIR");
        if (dir == nullptr)
            return;
        std::ofstream out(std::string(dir) + "/m22b-monorail-paint-truth.json");
        out << "{\n  \"g1\": {";
        // Keys as json.dumps(sort_keys=True) orders them: as text.
        std::map<std::string, const std::map<decltype(PaintUse{}.key()), PaintUse>*> byText;
        for (const auto& [id, list] : uses)
            byText[std::to_string(id)] = &list;
        bool firstId = true;
        for (const auto& [text, list] : byText)
        {
            out << (firstId ? "\n" : ",\n") << "    \"" << text << "\": [";
            firstId = false;
            bool first = true;
            for (const auto& [key, use] : *list)
            {
                out << (first ? "\n      " : ",\n      ");
                WriteUse(out, use);
                first = false;
            }
            out << "\n    ]";
        }
        out << "\n  },\n  \"paths\": {";
        std::map<std::string, size_t> pathKeys;
        for (size_t p = 0; p < kMonoPieces.size(); p++)
            for (size_t d = 0; d < 4; d++)
                pathKeys[std::string(kMonoPieces[p].name) + "/" + std::to_string(d)] = p * 4 + d;
        bool firstPath = true;
        for (const auto& [key, index] : pathKeys)
        {
            out << (firstPath ? "\n" : ",\n") << "    \"" << key << "\": [";
            firstPath = false;
            for (size_t i = 0; i < paths[index].size(); i++)
            {
                const auto& p = paths[index][i];
                out << (i == 0 ? "" : ", ") << "[" << p.x << ", " << p.y << ", " << p.z << ", " << p.yaw << ", " << p.pitch << "]";
            }
            out << "]";
        }
        out << "\n  },\n  \"pieces\": [";
        for (size_t i = 0; i < kMonoPieces.size(); i++)
            out << (i == 0 ? "" : ", ") << "\"" << kMonoPieces[i].name << "\"";
        out << "],\n  \"rideType\": " << static_cast<int>(RIDE_TYPE_MONORAIL) << ",\n  \"vehicleZOffset\": " << vehicleZOffset
            << "\n}\n";
    }
};

TEST_F(ZooMonorailCoverage, EveryG1ImageTheMonorailPaintsIsOpen)
{
    auto& repository = context->GetObjectRepository();
    const auto object = repository.FindObject(kMonorailObject) != nullptr ? kMonorailObject : kMonorailFallback;
    if (repository.FindObject(object) == nullptr)
        GTEST_SKIP() << "neither " << kMonorailObject << " nor " << kMonorailFallback << " is installed";

    buildMonorail(object);
    ASSERT_FALSE(layout.placements.empty());
    const auto* station = GetRide(RideId::FromUnderlying(0))->getStationObject();
    ASSERT_NE(station, nullptr);
    std::cout << "monorail object " << object << ", station object " << station->GetIdentifier() << "\n";
    ASSERT_EQ(station->GetIdentifier(), kPlainStation) << "the entrance mapping is for the plain station's g1 slots";

    const auto uses = coverMonorail(station);
    ASSERT_FALSE(uses.empty());
    writeTruth(uses);

    // Saturation: ids reached with up to 10 land steps equal those up to 12.
    std::set<uint32_t> upTo10, upTo12;
    std::map<PaintKind, std::set<uint32_t>> byKind;
    size_t useCount = 0;
    for (const auto& [id, list] : uses)
    {
        for (const auto& [key, use] : list)
        {
            useCount++;
            byKind[use.kind].insert(id);
            if (use.kind != PaintKind::support || use.landSteps <= kSaturationSteps)
                upTo10.insert(id);
            upTo12.insert(id);
        }
    }
    EXPECT_EQ(upTo10, upTo12) << "supports repeat per land step: more steps must add no new image";

    const auto graphics = std::make_shared<const OpenData::OpenBaseGraphics>(
        OpenData::LoadOpenBaseGraphics(std::string(ZOO_SOURCE_DATA_DIR) + "/g1-open"));
    OpenData::InstallOpenBaseGraphics(graphics);
    std::map<PaintKind, std::set<uint32_t>> missing;
    size_t missingTotal = 0;
    for (const auto& [kind, ids] : byKind)
        for (const auto id : ids)
            if (!OpenData::IsOpenG1(id))
            {
                missing[kind].insert(id);
                missingTotal++;
            }
    OpenData::ClearOpenBaseGraphics();

    std::cout << "monorail paints " << uses.size() << " g1 ids in " << useCount << " distinct uses\n";
    for (const auto kind : { PaintKind::track, PaintKind::support, PaintKind::station, PaintKind::entrance })
        std::cout << "  " << PaintKindName(kind) << ": " << byKind[kind].size() << " ids, " << missing[kind].size()
                  << " missing" << (missing[kind].empty() ? "" : " (" + Ranges(missing[kind]) + ")") << "\n";
    EXPECT_EQ(missingTotal, 0u) << missingTotal << " painted g1 images have no open art; by kind above";
}

// Diagnostic for M22b: track laid into a hillside makes the surface draw tunnel mouths. They are the land edge
// object's images (TerrainEdgeObject::BaseImageId + offset), not fixed g1 slots; this prints which ids, and whether the
// edge object's images are g1 (the fallback edge) or the object's own.
TEST_F(ZooMonorailCoverage, TunnelMouthsComeFromTheLandEdgeObject)
{
    auto& repository = context->GetObjectRepository();
    const auto object = repository.FindObject(kMonorailObject) != nullptr ? kMonorailObject : kMonorailFallback;
    if (repository.FindObject(object) == nullptr)
        GTEST_SKIP() << "no monorail object is installed";
    const auto paintIds = [&](int32_t steps, bool sortTiles = false) {
        reshape(steps, 0);
        for (const auto& [xy, owner] : layout.byTile)
            if (sortTiles)
                SortTileByBaseZ(TileCoordsXY{ xy.first, xy.second });
        std::set<uint32_t> ids;
        for (uint8_t rotation = 0; rotation < kNumOrthogonalDirections; rotation++)
        {
            auto session = std::make_unique<PaintSession>();
            session->rt.y = -100000;
            session->rt.height = 200000;
            session->rt.width = 200000;
            session->CurrentRotation = rotation;
            session->QuadrantBackIndex = std::numeric_limits<uint32_t>::max();
            PaintCallRecorder recorder;
            session->Recorder = &recorder;
            for (const auto& [xy, owner] : layout.byTile)
                TileElementPaintSetup(*session, TileCoordsXY{ xy.first, xy.second }.toCoordsXY());
            for (const auto& call : recorder.calls())
                ids.insert(call.imageIndex);
        }
        return ids;
    };
    buildMonorail(object);
    const auto level = paintIds(0);
    // The land four steps over the track, with every tile's elements back in base height order: the track is under the
    // surface and sorts before it, as when laid into a hillside.
    const auto hillside = paintIds(-4, true);
    std::set<uint32_t> tunnel;
    std::ranges::set_difference(hillside, level, std::inserter(tunnel, tunnel.end()));

    const auto* surface = MapGetSurfaceElementAt(TileCoordsXY{ 2, 2 });
    const auto* edge = surface->getEdgeObject();
    ASSERT_NE(edge, nullptr);
    std::cout << "tunnel images: " << tunnel.size() << " new ids (" << (tunnel.empty() ? "" : Ranges(tunnel)) << "); edge object "
              << edge->GetIdentifier() << " BaseImageId " << edge->BaseImageId << ", fallback images "
              << (edge->UsesFallbackImages() ? "yes" : "no") << ", SPR_G2_BEGIN " << SPR_G2_BEGIN << "\n";
    // Which loaded edge object each new image belongs to, and its offset (tunnels are +36..+83, cliffs +0..+10).
    auto& objects = context->GetObjectManager();
    for (const auto id : tunnel)
        for (ObjectEntryIndex i = 0; i < kMaxTerrainEdgeObjects; i++)
        {
            const auto* edgeObject = static_cast<const TerrainEdgeObject*>(objects.GetLoadedObject(ObjectType::terrainEdge, i));
            if (edgeObject != nullptr && id >= edgeObject->BaseImageId && id < edgeObject->BaseImageId + 100)
                std::cout << "  image " << id << " = " << edgeObject->GetIdentifier() << " + " << (id - edgeObject->BaseImageId)
                          << "\n";
        }
    std::set<uint32_t> g1Tunnel;
    for (const auto id : tunnel)
        if (id < SPR_G2_BEGIN)
            g1Tunnel.insert(id);
    std::cout << "  of which g1 slots: " << (g1Tunnel.empty() ? "none" : Ranges(g1Tunnel)) << "\n";
    EXPECT_FALSE(tunnel.empty());
}
