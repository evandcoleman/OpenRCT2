/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M18 step 11: the ride-through exhibit, end to end. An elevated monorail loop crosses a 6x6 zebra pen; six riders
// board and ride for 4800 ticks. Every tick is traced, and the five acceptance checks hold together:
//   1. the pen stays one valid enclosure every tick, and no zebra is ever loose;
//   2. no zebra stands on a painted support, under low track or on a station (AnimalTrackInvariant.h);
//   3. the ride rates above its twin over an empty fenced field;
//   4. riders gain happiness while the train is over the pen;
//   5. no zebra teleports.
// D-3226: the exhibit's monorail is rct2.ride.mono1; the zoo's own monorail runs the same checks in both modes.
// ZOO_MOTION_TRACE_DIR keeps the zebra traces and the train's (m18-ride-through-*.csv). M19 runs the same checks for
// the suspended monorail and the chairlift, whose cars hang below their track (m19-<ride>-*.csv).

#include "AnimalTrackInvariant.h"
#include "ScopedOpenMode.h"
#include "ZooRideFixture.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/opendata/OpenDataRuntime.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/enclosure/TrackClearance.h>
#include <openrct2/zoo/entity/AnimalRoute.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/rides/ZooRideSet.h>

#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <optional>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint32_t kRiders = 6;
    constexpr uint32_t kTicks = 4800;
    // The chairlift is rated once a train has run its stations, which takes longer than a circuit.
    constexpr uint32_t kRateTicks = 12000;
    constexpr size_t kPenTiles = 36;
    constexpr int32_t kGroundZ = 14 * kCoordsZStep;
    // A zebra (32) and headroom: the lowest underside that clears the pen (the steel fence, 24, is lower).
    constexpr int32_t kPenClearance = kGroundZ + 32 + kRideHeadroom;
    // The vehicle origin above the flat track element's base, read from the headless run (D-2906).
    int32_t OriginAboveBase(RideThroughRide ride)
    {
        switch (ride)
        {
            case RideThroughRide::suspendedMonorail:
                return 32;
            case RideThroughRide::chairlift:
                return 28;
            case RideThroughRide::monorail:
            case RideThroughRide::zooMonorail:
                break;
        }
        return 8;
    }
    // How far the car hangs below the element base, measured from the headless run: the test's own constants, so a
    // change to the production `HangingDropZ` table fails here instead of moving the expectation with it (D-2906).
    int32_t MeasuredHangingDrop(RideThroughRide ride)
    {
        switch (ride)
        {
            case RideThroughRide::suspendedMonorail:
                return 10;
            case RideThroughRide::chairlift:
                return 3;
            case RideThroughRide::monorail:
            case RideThroughRide::zooMonorail:
                break;
        }
        return 0;
    }
    // Side B climbs toward -y: the train meets the pen past the ramp on y 25 and leaves it at y 18.
    constexpr TileCoordsXY kPenEntry{ 12, kRideThroughPenTo.y + 1 };
    constexpr TileCoordsXY kPenExit{ 12, kRideThroughPenFrom.y - 1 };

    struct TrainSample
    {
        uint32_t tick{};
        uint16_t car{};
        CoordsXYZ position;
        uint8_t riders{};
    };
    // Each loaded rider's happiness peak over the pen against the approach tile, for the first pass of a loaded train.
    // A slow car decays between the view and the exit, so entry-to-exit would measure the ride, not the view.
    struct RiderGainProbe
    {
        std::map<EntityId, int32_t> baseline;
        std::map<EntityId, int32_t> peak;
        bool entered = false;
        bool left = false;

        void observe(GameState_t& gameState)
        {
            if (left)
                return; // the first pass only
            for (const auto* vehicle : EntityList<Vehicle>())
            {
                if (vehicle->num_peeps == 0)
                    continue;
                const TileCoordsXY tile{ CoordsXY{ vehicle->x, vehicle->y } };
                if (tile.x != kPenEntry.x)
                    continue;
                const bool approaching = tile.y == kPenEntry.y + 1;
                const bool over = tile.y <= kPenEntry.y && tile.y >= kPenExit.y;
                if (over)
                    entered = true;
                if (entered && tile == kPenExit)
                    left = true;
                for (uint8_t seat = 0; seat < vehicle->num_peeps; seat++)
                {
                    const auto* guest = gameState.entities.getEntity<Guest>(vehicle->peep[seat]);
                    if (guest == nullptr)
                        continue;
                    if (approaching && !baseline.contains(guest->id))
                        baseline[guest->id] = guest->happinessTarget;
                    if (over && baseline.contains(guest->id))
                        peak[guest->id] = std::max<int32_t>(peak.contains(guest->id) ? peak[guest->id] : 0, guest->happinessTarget);
                }
            }
        }

        int32_t gain() const
        {
            int32_t total = 0;
            for (const auto& [id, top] : peak)
                total += top - baseline.at(id);
            return total;
        }
    };
} // namespace

class ZooRideThrough : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(RideObjectOf(RideThroughRide::monorail)) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
        seed();
    }

    ScriptedParkResult build(RideThroughPen pen, RideThroughRide ride = RideThroughRide::monorail)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        auto result = BuildRideThrough(builder, pen, kRiders, ride).finish();
        EXPECT_TRUE(result.success) << result.error;
        return result;
    }

    // The checks below, for any ride over the pen.
    void checkRideOverZebras(RideThroughRide ride, const std::string& label);

    // Ticks until the ride is rated, feeding the animals; returns its excitement.
    // `probe`, when given, watches the riders over the same ticks: a train can pass the pen while the ride is rated.
    int32_t ratedExcitement(const ScriptedParkResult& result, RiderGainProbe* probe = nullptr)
    {
        auto* ride = GetRide(result.rides.front());
        for (uint32_t t = 0; t < kRateTicks && (ride->ratings.isNull() || !ride->flags.has(RideFlag::tested)); t++)
        {
            tick(1);
            if (probe != nullptr)
                probe->observe(gameState());
        }
        return ride->ratings.isNull() ? -1 : ride->ratings.excitement;
    }

    static void feed()
    {
        for (auto* animal : EntityList<Animal>())
        {
            animal->fullness = Animal::kMaxNeed;
            animal->thirst = Animal::kMaxNeed;
        }
    }

    static std::string traceDir()
    {
        const char* dir = std::getenv("ZOO_MOTION_TRACE_DIR");
        return dir == nullptr ? std::string() : std::string(dir);
    }

    static void writeTrain(const std::vector<TrainSample>& samples, const std::string& path)
    {
        std::ofstream out(path);
        out << "tick,car,x,y,z,riders\n";
        for (const auto& s : samples)
            out << s.tick << ',' << s.car << ',' << s.position.x << ',' << s.position.y << ',' << s.position.z << ','
                << int32_t{ s.riders } << '\n';
    }
};

void ZooRideThrough::checkRideOverZebras(RideThroughRide ride, const std::string& label)
{
    if (context->GetObjectRepository().FindObject(RideObjectOf(ride)) == nullptr)
        GTEST_SKIP() << RideObjectOf(ride) << " is not installed in build/data/object";
    // 3. The grass twin first, then the exhibit.
    const auto grass = build(RideThroughPen::grassUnderTrack, ride);
    // With nothing to look at, a loaded train crossing the same tiles must add no happiness (the view is the gain).
    RiderGainProbe grassProbe;
    const auto grassExcitement = ratedExcitement(grass, &grassProbe);
    for (uint32_t t = 0; t < (ride == RideThroughRide::chairlift ? kRateTicks : kTicks) && !grassProbe.left; t++)
    {
        tick(1);
        grassProbe.observe(gameState());
    }
    const auto result = build(RideThroughPen::zebrasUnderTrack, ride);
    if (ride == RideThroughRide::zooMonorail)
    {
        // The zoo's own object in both modes; in open mode its images are its own (the gate's rule).
        const auto* object = context->GetObjectManager().GetLoadedObject(ObjectType::ride, GetRide(result.rides.front())->subtype);
        ASSERT_NE(object, nullptr);
        EXPECT_EQ(object->GetIdentifier(), "zoo.ride.monorail");
        if (OpenData::IsNoRCT2Mode())
            EXPECT_TRUE(HasOpenArt(*object)) << "open mode builds the monorail with its own art";
    }
    tick(1);
    const auto& pens = GetZooState(gameState()).enclosures;
    ASSERT_EQ(pens.all().size(), 1u);
    const auto penId = pens.all().front().id;
    const auto trackTiles = CaptureTrackTiles({ 4, 10 }, { 16, 32 });
    if (ride == RideThroughRide::monorail || ride == RideThroughRide::zooMonorail)
        ASSERT_TRUE(trackTiles.pylons.contains({ 12, 20 }) && trackTiles.pylons.contains({ 12, 24 }))
            << "the pen's two footings are painted";
    else
        ASSERT_FALSE(trackTiles.pylons.empty()) << "the ride paints supports";

    // The footings under the ride must not cut the pen: every free tile routes to every other (D-2907).
    {
        const EnclosureMapView view;
        const auto* pen = pens.get(penId);
        std::vector<TileCoordsXY> free;
        for (const auto& tile : pen->tiles)
            if (!view.contents(tile).hasFooting)
                free.push_back(tile);
        ASSERT_FALSE(free.empty());
        for (const auto& goal : free)
            EXPECT_TRUE(goal == free.front() || NextStepToward(*pen, view, free.front(), goal).has_value())
                << "no route to " << goal.x << "," << goal.y << " round the footings";
    }

    std::map<EntityId, AnimalMotionTrace> zebras;
    std::vector<TrainSample> train;
    std::vector<std::string> penBreaks;
    RiderGainProbe probe;
    int32_t lowestUnderside = std::numeric_limits<int32_t>::max();
    uint32_t maxGaitStep = 1;
    for (auto* animal : EntityList<Animal>())
    {
        zebras[animal->id].push_back(SampleOf(0, *animal));
        if (const auto* object = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal->speciesIndex))
            maxGaitStep = std::max(maxGaitStep, (object->getSpecies().gaits.run >> 16) + 1);
    }

    // The chairlift is rated only after a train has run its stations.
    const uint32_t ticks = ride == RideThroughRide::chairlift ? kRateTicks : kTicks;
    for (uint32_t t = 1; t <= ticks; t++)
    {
        feed();
        tick(1);
        // 1. One valid enclosure, every tick.
        const auto* pen = pens.get(penId);
        if (pen == nullptr || pen->tiles.size() != kPenTiles)
            penBreaks.push_back("tick " + std::to_string(t));
        for (auto* animal : EntityList<Animal>())
        {
            zebras[animal->id].push_back(SampleOf(t, *animal));
            if (!animal->isHoused())
                penBreaks.push_back("tick " + std::to_string(t) + ": animal " + std::to_string(animal->id.ToUnderlying()) + " loose");
        }
        // 4. The first loaded pass over the pen.
        probe.observe(gameState());
        uint16_t car = 0;
        for (const auto* vehicle : EntityList<Vehicle>())
        {
            train.push_back({ t, car++, vehicle->getLocation(), vehicle->num_peeps });
            // The car's underside over the pen, from its origin: the element base it rides on less the hanging drop.
            const TileCoordsXY here{ CoordsXY{ vehicle->x, vehicle->y } };
            if (here.x >= kRideThroughPenFrom.x && here.x <= kRideThroughPenTo.x && here.y >= kRideThroughPenFrom.y
                && here.y <= kRideThroughPenTo.y)
                lowestUnderside = std::min(lowestUnderside, vehicle->z - OriginAboveBase(ride) - MeasuredHangingDrop(ride));
        }
    }

    const int32_t gainOverPen = probe.gain();
    const auto excitement = GetRide(result.rides.front())->ratings.excitement;
    RecordProperty("excitementGrass", grassExcitement);
    RecordProperty("excitementZebras", excitement);
    RecordProperty("riderGainOverPen", gainOverPen);
    RecordProperty("penViews", static_cast<int32_t>(pens.get(penId) == nullptr ? 0 : pens.get(penId)->stats.views));

    EXPECT_GE(lowestUnderside, kPenClearance) << "the car's underside clears the zebras and their headroom over the pen";
    EXPECT_TRUE(penBreaks.empty()) << "1. pen broken: " << penBreaks.size() << " times, first " << penBreaks.front();
    std::string trackViolations;
    std::string teleports;
    for (const auto& [id, trace] : zebras)
    {
        if (const auto v = TrackTileViolations(trace, trackTiles); !v.empty())
            trackViolations += v.front() + "; ";
        if (const auto v = TeleportViolations(trace, static_cast<int32_t>(maxGaitStep)); !v.empty())
            teleports += v.front() + "; ";
        if (const auto dir = traceDir(); !dir.empty())
            WriteTraceCsv(trace, dir + "/" + label + "-zebra-" + std::to_string(id.ToUnderlying()) + ".csv");
    }
    if (const auto dir = traceDir(); !dir.empty())
        writeTrain(train, dir + "/" + label + "-train.csv");
    EXPECT_EQ(trackViolations, "") << "2. zebras on track tiles";
    ASSERT_GT(grassExcitement, 0) << "the grass twin was rated";
    EXPECT_GT(excitement, grassExcitement) << "3. the view adds excitement";
    ASSERT_TRUE(grassProbe.entered && grassProbe.left) << "4. a loaded train crossed the grass twin";
    EXPECT_EQ(grassProbe.gain(), 0) << "4. riders gain nothing over the grass twin";
    ASSERT_TRUE(probe.entered && probe.left) << "4. a loaded train crossed the pen";
    EXPECT_GT(gainOverPen, 0) << "4. riders gained happiness over the pen";
    EXPECT_EQ(teleports, "") << "5. no zebra teleports";
}

TEST_F(ZooRideThrough, MonorailOverZebras)
{
    checkRideOverZebras(RideThroughRide::monorail, "m18-ride-through");
}

// The zoo's own monorail (M22b): the same five checks hold in RCT2 mode and in open mode (ZOO_NO_RCT2).
class ZooRideThroughModes
    : public ZooRideThrough
    , public testing::WithParamInterface<bool>
{
};

TEST_P(ZooRideThroughModes, ZooMonorailOverZebras)
{
    std::optional<ScopedOpenMode> openMode;
    if (GetParam())
        openMode.emplace();
    checkRideOverZebras(RideThroughRide::zooMonorail, GetParam() ? "m22b-ride-through-open" : "m22b-ride-through-rct2");
}

INSTANTIATE_TEST_SUITE_P(
    Modes, ZooRideThroughModes, testing::Bool(),
    [](const testing::TestParamInfo<bool>& info) { return info.param ? "OpenMode" : "Rct2Mode"; });

// M19: the same checks for the hanging rides (D-2906).
TEST_F(ZooRideThrough, SuspendedMonorailOverZebras)
{
    checkRideOverZebras(RideThroughRide::suspendedMonorail, "m19-smono");
}

TEST_F(ZooRideThrough, ChairliftOverZebras)
{
    checkRideOverZebras(RideThroughRide::chairlift, "m19-chairlift");
}
