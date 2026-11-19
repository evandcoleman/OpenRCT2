/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M22b step 16 (D-3216, D-3225): the zoo monorail train runs the ride-through loop, and every tick, in a view rotation
// that turns each tick, each car is painted through the engine's vehicle painter into a PaintCallRecorder. The image
// it names is decoded from the loaded object and the lowest pixel of its bogies is measured against the engine's own
// truth, never against the track art:
//   - the car sits on the engine's path point for its piece, direction and progress (the committed paint-truth
//     file), within 1 unit;
//   - its bogies' lowest pixel lies on the rail line: the bogies' contact patch, posed on that path point at the
//     heading and pitch of the image drawn and projected with the engine's projection, within 1 screen px.
// A per-tick trace of every car (position, yaw, pitch, image, drawn) is checked for the presentation invariants:
// every car is drawn every tick, never visible-hidden-visible; no car moves faster than its velocity allows; its yaw
// changes by at most one frame a tick. With ZOO_MOTION_TRACE_DIR the trace is written as m22b-vehicle-anchor-*.csv.

#include "ScopedOpenMode.h"
#include "ZooRideFixture.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/zoo/harness/MonorailTrainTrace.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <optional>
#include <set>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint32_t kRiders = 6;
    // Two laps of the loop and the stations' dwell: past the first, every piece has carried a car.
    constexpr uint32_t kTicks = 2400;
    constexpr int32_t kPositionTolerance = 1;
    constexpr int32_t kRowTolerance = 1;
    constexpr uint8_t kRotations = 4;

    std::string TruthPath()
    {
        return std::string(ZOO_SOURCE_DATA_DIR) + "/../../docs/zoo/audit/m22b-monorail-paint-truth.json";
    }

    std::string TraceDir()
    {
        const char* dir = std::getenv("ZOO_MOTION_TRACE_DIR");
        return dir == nullptr ? std::string() : std::string(dir);
    }
} // namespace

class ZooVehicleAnchor
    : public ZooTestFixture
    , public testing::WithParamInterface<bool>
{
protected:
    // Graphics on, so the car's images have real pixels (as the carousel fixture does).
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(RideObjectOf(RideThroughRide::zooMonorail)) == nullptr)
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

    // Runs the ride-through train for kTicks and returns every tick's samples.
    std::vector<std::vector<CarSample>> run()
    {
        ScriptedParkBuilder builder(gameState(), *context);
        const auto result = BuildRideThrough(builder, RideThroughPen::grassUnderTrack, kRiders, RideThroughRide::zooMonorail).finish();
        EXPECT_TRUE(result.success) << result.error;
        std::vector<std::vector<CarSample>> ticks;
        if (!result.success || result.rides.empty())
            return ticks;
        const auto* ride = GetRide(result.rides.front());
        for (uint32_t t = 0; t < kTicks; t++)
        {
            tick(1);
            ticks.push_back(SampleTrain(*ride, t, static_cast<uint8_t>(t % kRotations)));
        }
        return ticks;
    }

    static void writeTrace(const MonorailTruth& truth, const std::vector<std::vector<CarSample>>& ticks, const std::string& path)
    {
        std::ofstream out(path);
        out << "tick,car,rotation,x,y,z,yaw,pitch,velocity,piece,direction,progress,drawn,image,group,rank,paintedYaw,"
               "anchorZ,bogieBottomRow,expectedBottomRow\n";
        for (const auto& samples : ticks)
            for (const auto& s : samples)
                out << s.tick << ',' << s.car << ',' << int(s.rotation) << ',' << s.position.x << ',' << s.position.y << ','
                    << s.position.z << ',' << int(s.yaw) << ',' << int(s.pitch) << ',' << s.velocity << ',' << s.trackType
                    << ',' << int(s.trackDirection) << ',' << s.trackProgress << ',' << s.drawn << ',' << s.image << ','
                    << int(s.group) << ',' << int(s.rank) << ',' << int(s.paintedYaw) << ',' << s.anchorZ << ','
                    << (s.bogieBottomRow.has_value() ? std::to_string(*s.bogieBottomRow) : std::string()) << ','
                    << (ExpectedBogieBottomRow(truth, s).has_value() ? std::to_string(*ExpectedBogieBottomRow(truth, s)) : std::string())
                    << '\n';
    }
};

TEST_P(ZooVehicleAnchor, BogiesSitOnTheRailLineAndTheTrainMovesCleanly)
{
    std::optional<ScopedOpenMode> openMode;
    if (GetParam())
        openMode.emplace();
    const auto truth = MonorailTruth::Load(TruthPath());
    ASSERT_TRUE(truth.has_value()) << "the paint-truth file " << TruthPath();
    const auto ticks = run();
    ASSERT_EQ(ticks.size(), kTicks);

    std::set<uint16_t> pieces;
    std::set<std::pair<uint8_t, uint8_t>> groups; // (group, rank) painted
    std::set<uint8_t> rotations;
    std::set<uint16_t> cars;
    int32_t worstRow = 0;
    int32_t worstPosition = 0;
    uint32_t measured = 0;
    std::vector<std::string> anchor;
    for (const auto& samples : ticks)
    {
        for (const auto& s : samples)
        {
            cars.insert(s.car);
            pieces.insert(s.trackType);
            rotations.insert(s.rotation);
            if (s.drawn)
                groups.insert({ s.group, s.rank });
            std::optional<int32_t> error;
            for (auto& v : TrainAnchorViolations(*truth, s, kPositionTolerance, kRowTolerance, &error))
                if (anchor.size() < 12)
                    anchor.push_back(std::move(v));
            if (error.has_value())
            {
                measured++;
                worstRow = std::max(worstRow, std::abs(*error));
            }
            if (const auto position = TruthPosition(*truth, s); position.has_value())
                worstPosition = std::max(
                    { worstPosition, std::abs(position->x - s.position.x), std::abs(position->y - s.position.y),
                      std::abs(position->z - s.position.z) });
        }
    }
    RecordProperty("worstBogieRowError", worstRow);
    RecordProperty("worstPositionError", worstPosition);
    RecordProperty("bogieMeasurements", static_cast<int>(measured));
    if (const auto dir = TraceDir(); !dir.empty())
        writeTrace(*truth, ticks, dir + (GetParam() ? "/m22b-vehicle-anchor-open-train.csv" : "/m22b-vehicle-anchor-rct2-train.csv"));

    // The loop's pieces and the car's three pitch groups, up and down, all carried a car in every view rotation.
    EXPECT_GE(cars.size(), 2u) << "the train has a head and a tail car";
    EXPECT_EQ(rotations.size(), size_t{ kRotations });
    for (const auto piece : { TrackElemType::beginStation, TrackElemType::middleStation, TrackElemType::endStation,
                              TrackElemType::flat, TrackElemType::rightQuarterTurn3Tiles, TrackElemType::flatToUp25,
                              TrackElemType::up25, TrackElemType::up25ToFlat, TrackElemType::flatToDown25,
                              TrackElemType::down25, TrackElemType::down25ToFlat })
        EXPECT_TRUE(pieces.contains(static_cast<uint16_t>(piece))) << "no car rode piece " << static_cast<int>(piece);
    for (const auto group : { CarGroup::flat, CarGroup::slopes12, CarGroup::slopes25 })
        for (const uint8_t rank : { uint8_t{ 0 }, uint8_t{ 1 } })
            if (group != CarGroup::flat || rank == 0)
                EXPECT_TRUE(groups.contains({ static_cast<uint8_t>(group), rank }))
                    << "no image of group " << static_cast<int>(group) << " rank " << int(rank) << " was drawn";
    EXPECT_GT(measured, 1000u);

    EXPECT_TRUE(anchor.empty()) << "the first of " << anchor.size() << " anchor violations: " << (anchor.empty() ? "" : anchor.front());
    for (const auto& v : TrainTraceViolations(ticks))
        ADD_FAILURE() << v;
}

INSTANTIATE_TEST_SUITE_P(
    Modes, ZooVehicleAnchor, testing::Bool(),
    [](const testing::TestParamInfo<bool>& info) { return info.param ? "OpenMode" : "Rct2Mode"; });
