/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M22a step 9 (spec §M22, D-3216): in an open-art-only zoo park four scripted guests ride the zoo carousel through the
// guests' own pathfinding and boarding code: they walk in by the entrance, ride one cycle and leave by the exit. No
// ambient spawns.
//
// A per-tick trace of each guest (position, state, sub-state, seat) and of the carousel (animation frame, orientation,
// riders aboard) is checked against the presentation invariants:
//   - no teleport: a visible guest never moves more than a walking step in one tick;
//   - a guest is hidden exactly while it is aboard, and the carousel paints one rider for every hidden guest
//     (num_peeps);
//   - it reappears on the carousel's own tiles and walks out over the exit;
//   - the animation frame stays in 0..127 and advances by at most one step a tick (bar the departure restart from the
//     rest frame, D-3220);
//   - each painted image is the one MerryGoRound.cpp's formula names for the frame: the structure base + (r & 31) and,
//     per rider pair, base + 32 + ((offset + r) % 128 - 13) when that is under 68 (checked with the paint recorder in
//     all four view rotations every 32 ticks).
// With ZOO_CAROUSEL_TRACE set the trace is written there as CSV for the native-pixel review.

#include "ScopedOpenMode.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/paint/Paint.h>
#include <openrct2/paint/PaintCallRecorder.h>
#include <openrct2/paint/tile_element/Paint.TileElement.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideEntry.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <set>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kCarousel = "zoo.ride.carousel";
    constexpr uint8_t kLandHeight = 14;
    constexpr TileCoordsXY kCentre{ 10, 10 };
    constexpr TileCoordsXY kEntrance{ 10, 8 };
    constexpr TileCoordsXY kExit{ 10, 12 };
    constexpr TileCoordsXY kPathFrom{ 3, 7 };
    // The guests start on the path in front of the entrance: the carousel seats riders in pairs (Vehicle::IsUsedInPairs)
    // and a guest whose partner is still wandering rejoins the queue, so they arrive together.
    constexpr TileCoordsXY kRidersFrom{ 10, 7 };
    constexpr uint32_t kGuests = 4;
    constexpr int32_t kMaxStepPerTick = 4; // a guest walks at most a few units a tick; a teleport is a tile or more
    constexpr uint32_t kMaxTicks = 30000; // guests wait out the first (testing) cycles; a run takes about a second
    constexpr uint32_t kPaintEvery = 32;

    // MerryGoRound.cpp
    constexpr std::array<uint32_t, 8> kRiderOffsets{ 0, 32, 64, 96, 16, 48, 80, 112 };
    constexpr uint32_t kRiderFirstStep = 13;
    constexpr uint32_t kRiderFrames = 68;
    constexpr uint32_t kFrames = 128;
    // PaintMerryGoRound draws the whole carousel from six of its nine tiles (track sequences 1, 3, 5, 6, 7 and 8), each
    // clipped to its own quadrant, so every image appears six times a paint.
    constexpr uint32_t kPaintTiles = 6;
    // kMerryGoRoundAnimationEnd rests on frame 126 and the next departure restarts at 0 (Vehicle.Station.cpp): a 2-step
    // (5.6 degree) snap of the stopped carousel, upstream sim behaviour kept as an accepted risk (D-3220).
    constexpr uint8_t kRestFrame = 126;

    struct GuestRow
    {
        bool exists;
        bool hidden;
        CoordsXYZ pos;
        PeepState state;
        PeepRideSubState subState;
        uint8_t seat;
    };

    struct TraceRow
    {
        uint32_t tick;
        std::array<GuestRow, kGuests> guests;
        bool hasVehicle;
        uint8_t frame;
        uint8_t orientation;
        uint8_t ridersAboard;
        uint8_t vehicleStatus;
    };

    // The rotation offset MerryGoRound.cpp paints in view rotation `rotation`.
    uint32_t RotationOffset(const TraceRow& r, uint8_t rotation)
    {
        return (r.frame + ((((r.orientation >> 3) + rotation) << 5))) % kFrames;
    }

    // The object image offsets (from the car's base image) the formula names for this row in view rotation `rotation`.
    std::multiset<uint32_t> ExpectedImages(const TraceRow& r, uint8_t rotation)
    {
        const auto offset = RotationOffset(r, rotation);
        std::vector<uint32_t> once{ offset & 0x1F };
        for (uint32_t peep = 0; peep < 16 && peep < r.ridersAboard; peep += 2)
        {
            const uint32_t k = (kRiderOffsets[peep / 2] + offset) % kFrames - kRiderFirstStep; // unsigned, as the engine
            if (k < kRiderFrames)
                once.push_back(32 + k);
        }
        std::multiset<uint32_t> out;
        for (uint32_t tile = 0; tile < kPaintTiles; tile++)
            out.insert(once.begin(), once.end());
        return out;
    }
} // namespace

class ZooCarouselOpenMode : public ZooTestFixture
{
protected:
    // Graphics on, so the carousel's images get real ids past g1 and the recorder can tell them apart (as the coverage
    // harness does); nothing else here depends on it.
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kCarousel) == nullptr)
            GTEST_SKIP() << "the zoo objects are not installed (ninja -C build install)";
        gOpenRCT2NoGraphics = false;
        context->GetObjectManager().UnloadAll();
        seed();
    }
    void TearDown() override
    {
        gOpenRCT2NoGraphics = true;
        ZooTestFixture::TearDown();
    }

    struct Built
    {
        RideId ride;
        std::vector<EntityId> guests;
    };

    // An open-art zoo park with the carousel on a path loop: entrance on its -y side, exit on its +y side.
    Built build()
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(20, 20)
            .flatLand(kLandHeight)
            .ownAll()
            .loadObject(ScriptedParkBuilder::kDefaultSpecies)
            .pathLine(kPathFrom, { 14, 7 })
            .pathLine({ 14, 7 }, { 14, 13 })
            .pathLine({ 14, 13 }, { 10, 13 });
        const auto z = MapGetSurfaceElementAt(kCentre)->getBaseZ();
        builder.openArtOnly(true); // D-3471: the zoo carousel exists only in open-art parks
        builder.ride(kCarousel)
            .track(TrackElemType::flatTrack3x3, kCentre, 0, z)
            .rideEntrance(kEntrance)
            .rideExit(kExit)
            .openRide()
            .boardRiders(kRidersFrom, kGuests);
        auto result = builder.finish();
        EXPECT_TRUE(result.success) << result.error;
        // Scripted, not ambient: with no mechanic hired a breakdown would stop the carousel for good.
        gameState().cheats.disableAllBreakdowns = true;
        if (!result.success || result.rides.empty())
            return {};
        return { result.rides.front(), result.riders };
    }

    TraceRow sample(uint32_t tick, const Built& built)
    {
        TraceRow row{ tick, {}, false, 0, 0, 0, 0 };
        for (size_t i = 0; i < built.guests.size() && i < kGuests; i++)
        {
            auto* guest = getGameState().entities.getEntity<Guest>(built.guests[i]);
            if (guest == nullptr)
            {
                row.guests[i] = { false, false, {}, PeepState::falling, PeepRideSubState::atEntrance, 0 };
                continue;
            }
            const auto pos = guest->getLocation();
            row.guests[i] = { true, pos.x == kLocationNull, pos, guest->state, guest->rideSubState, guest->currentSeat };
        }
        auto* ride = GetRide(built.ride);
        auto* vehicle = ride == nullptr ? nullptr : getGameState().entities.getEntity<Vehicle>(ride->vehicles[0]);
        if (vehicle != nullptr)
        {
            row.hasVehicle = true;
            row.frame = vehicle->flatRideAnimationFrame;
            row.orientation = vehicle->orientation;
            row.ridersAboard = vehicle->num_peeps;
            row.vehicleStatus = static_cast<uint8_t>(vehicle->status);
        }
        return row;
    }

    // Paints the carousel's 3x3 in `rotation` and returns its own images as offsets from the car's base image.
    std::multiset<uint32_t> paintedImages(const Ride& ride, uint8_t rotation)
    {
        const auto* entry = ride.getRideEntry();
        const uint32_t base = entry->Cars[0].baseImageId;
        auto session = std::make_unique<PaintSession>();
        session->rt.y = -100000;
        session->rt.height = 200000;
        session->rt.width = 200000;
        session->CurrentRotation = rotation;
        session->QuadrantBackIndex = std::numeric_limits<uint32_t>::max();
        PaintCallRecorder recorder;
        session->Recorder = &recorder;
        for (int32_t y = kCentre.y - 1; y <= kCentre.y + 1; y++)
            for (int32_t x = kCentre.x - 1; x <= kCentre.x + 1; x++)
                TileElementPaintSetup(*session, TileCoordsXY{ x, y }.toCoordsXY());
        std::multiset<uint32_t> out;
        for (const auto& call : recorder.calls())
            if (call.imageIndex >= base && call.imageIndex < base + 32 + kRiderFrames)
                out.insert(call.imageIndex - base);
        return out;
    }

    static void writeTrace(const std::vector<TraceRow>& trace)
    {
        const char* path = std::getenv("ZOO_CAROUSEL_TRACE");
        if (path == nullptr)
            return;
        std::ofstream out(path);
        out << "tick,guest,exists,hidden,x,y,z,state,subState,seat,frame,orientation,ridersAboard,vehicleStatus\n";
        for (const auto& r : trace)
            for (size_t i = 0; i < kGuests; i++)
            {
                const auto& g = r.guests[i];
                out << r.tick << ',' << i << ',' << g.exists << ',' << g.hidden << ',' << g.pos.x << ',' << g.pos.y << ','
                    << g.pos.z << ',' << static_cast<int>(g.state) << ',' << static_cast<int>(g.subState) << ','
                    << static_cast<int>(g.seat) << ',' << static_cast<int>(r.frame) << ','
                    << static_cast<int>(r.orientation) << ',' << static_cast<int>(r.ridersAboard) << ','
                    << static_cast<int>(r.vehicleStatus) << '\n';
            }
    }
};

TEST_F(ZooCarouselOpenMode, FourGuestsRideOneCycleAndLeave)
{
    ScopedOpenMode openMode;
    const auto built = build();
    ASSERT_EQ(built.guests.size(), kGuests);
    auto* ride = GetRide(built.ride);
    ASSERT_NE(ride, nullptr);

    std::vector<TraceRow> trace;
    std::array<bool, kGuests> rode{}, left{};
    uint32_t paintChecks = 0, ridersPainted = 0;
    uint32_t tick = 0;
    for (; tick < kMaxTicks; tick++)
    {
        trace.push_back(sample(tick, built));
        const auto& row = trace.back();
        for (size_t i = 0; i < kGuests; i++)
        {
            const auto& g = row.guests[i];
            rode[i] = rode[i] || g.state == PeepState::onRide;
            const bool atExit = g.exists && !g.hidden && TileCoordsXY(g.pos) == kExit;
            left[i] = left[i] || (rode[i] && atExit);
        }
        if (row.hasVehicle && tick % kPaintEvery == 0)
        {
            for (uint8_t rotation = 0; rotation < kNumOrthogonalDirections; rotation++)
            {
                const auto painted = paintedImages(*ride, rotation);
                EXPECT_EQ(painted, ExpectedImages(row, rotation)) << "tick " << tick << " rotation " << int(rotation)
                                                                 << " frame " << int(row.frame);
                ridersPainted += static_cast<uint32_t>(painted.size()) / kPaintTiles - 1;
            }
            paintChecks++;
        }
        if (std::all_of(left.begin(), left.end(), [](bool b) { return b; }))
            break;
        this->tick(1);
    }
    writeTrace(trace);

    for (size_t i = 0; i < kGuests; i++)
    {
        EXPECT_TRUE(rode[i]) << "guest " << i << " never rode within " << tick << " ticks";
        EXPECT_TRUE(left[i]) << "guest " << i << " never walked out over the exit";
    }
    EXPECT_GT(paintChecks, 0u);
    EXPECT_GT(ridersPainted, 0u) << "no rider was ever painted";

    const auto inRide = [](const CoordsXYZ& p) {
        const auto t = TileCoordsXY(p);
        return std::abs(t.x - kCentre.x) <= 1 && std::abs(t.y - kCentre.y) <= 1;
    };
    for (size_t t = 0; t < trace.size(); t++)
    {
        const auto& r = trace[t];
        uint32_t hidden = 0;
        for (size_t i = 0; i < kGuests; i++)
        {
            const auto& g = r.guests[i];
            ASSERT_TRUE(g.exists) << "guest " << i << " vanished at tick " << r.tick;
            // Aboard: riding, or waiting its turn to step off (Guest::updateRideLeaveVehicle lets riders off in reverse
            // seat order), while the carousel still paints it as a rider.
            const bool aboard = g.state == PeepState::onRide
                || (g.state == PeepState::leavingRide && g.subState == PeepRideSubState::leaveVehicle);
            EXPECT_EQ(g.hidden, aboard) << "guest " << i << " tick " << r.tick << ": hidden exactly while aboard";
            hidden += g.hidden;
            if (t == 0)
                continue;
            const auto& p = trace[t - 1].guests[i];
            if (!g.hidden && !p.hidden)
            {
                const auto step = std::max(
                    { std::abs(g.pos.x - p.pos.x), std::abs(g.pos.y - p.pos.y), std::abs(g.pos.z - p.pos.z) });
                EXPECT_LE(step, kMaxStepPerTick) << "guest " << i << " jumped at tick " << r.tick;
            }
            if (p.hidden && !g.hidden)
                EXPECT_TRUE(inRide(g.pos)) << "guest " << i << " reappeared off the carousel at tick " << r.tick;
            if (!p.hidden && g.hidden)
                EXPECT_TRUE(inRide(p.pos)) << "guest " << i << " boarded from off the carousel at tick " << r.tick;
        }
        if (r.hasVehicle)
        {
            EXPECT_EQ(r.ridersAboard, hidden) << "tick " << r.tick << ": one painted rider per hidden guest";
            EXPECT_LT(r.frame, kFrames);
            if (t > 0 && trace[t - 1].hasVehicle)
            {
                const auto before = trace[t - 1].frame;
                const uint32_t advance = (r.frame + kFrames - before) % kFrames;
                const bool restart = before == kRestFrame && r.frame == 0;
                EXPECT_TRUE(advance <= 1 || restart) << "tick " << r.tick << ": the carousel skipped from frame "
                                                     << int(before) << " to " << int(r.frame);
            }
        }
    }
}
