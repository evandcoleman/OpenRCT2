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

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/GameState.h>
#include <openrct2/SpriteIds.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/object/StationObject.h>
#include <openrct2/opendata/BaseGraphics.h>
#include <openrct2/paint/Paint.h>
#include <openrct2/paint/PaintCallRecorder.h>
#include <openrct2/paint/tile_element/Paint.TileElement.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/Slope.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/rides/OpenTrackSet.h>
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

TEST_F(ZooOpenTrackCoverage, TheCarouselIsTheOnlyOpenTypeInM22a)
{
    ASSERT_EQ(OpenTrackRideTypes().size(), 1u);
    EXPECT_TRUE(IsOpenTrackRideType(RIDE_TYPE_MERRY_GO_ROUND));
    EXPECT_FALSE(IsOpenTrackRideType(RIDE_TYPE_MONORAIL));
    EXPECT_TRUE(IsOpenTrackPieceAllowed(RIDE_TYPE_MERRY_GO_ROUND, TrackElemType::flatTrack3x3));
    EXPECT_FALSE(IsOpenTrackPieceAllowed(RIDE_TYPE_MERRY_GO_ROUND, TrackElemType::flat));
    EXPECT_FALSE(IsOpenTrackPieceAllowed(RIDE_TYPE_MONORAIL, TrackElemType::flat));
    // The monorail's twelve D-3202 pieces are named now (the piece gate and EveryG1ImageTheMonorailPaintsIsOpen read
    // them) but it is not an open type until its art makes the coverage test green.
    EXPECT_EQ(OpenTrackPieces(RIDE_TYPE_MONORAIL).size(), 12u);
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
