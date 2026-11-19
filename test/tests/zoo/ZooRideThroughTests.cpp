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
// ZOO_MOTION_TRACE_DIR keeps the zebra traces and the train's (m18-ride-through-*.csv).

#include "AnimalTrackInvariant.h"
#include "ZooRideFixture.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/object/AnimalObject.h>

#include <cstdlib>
#include <fstream>
#include <map>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr uint32_t kRiders = 6;
    constexpr uint32_t kTicks = 4800;
    constexpr size_t kPenTiles = 36;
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
} // namespace

class ZooRideThrough : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kMonorail) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
        seed();
    }

    ScriptedParkResult build(RideThroughPen pen)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        auto result = BuildRideThrough(builder, pen, kRiders).finish();
        EXPECT_TRUE(result.success) << result.error;
        return result;
    }

    // Ticks until the ride is rated, feeding the animals; returns its excitement.
    int32_t ratedExcitement(const ScriptedParkResult& result)
    {
        auto* ride = GetRide(result.rides.front());
        for (uint32_t t = 0; t < kTicks && (ride->ratings.isNull() || !ride->flags.has(RideFlag::tested)); t++)
            tick(1);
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

TEST_F(ZooRideThrough, MonorailOverZebras)
{
    // 3. The grass twin first, then the exhibit.
    const auto grassExcitement = ratedExcitement(build(RideThroughPen::grassUnderTrack));
    const auto result = build(RideThroughPen::zebrasUnderTrack);
    tick(1);
    const auto& pens = GetZooState(gameState()).enclosures;
    ASSERT_EQ(pens.all().size(), 1u);
    const auto penId = pens.all().front().id;
    const auto trackTiles = CaptureTrackTiles({ 4, 10 }, { 16, 32 });
    ASSERT_TRUE(trackTiles.pylons.contains({ 12, 20 }) && trackTiles.pylons.contains({ 12, 24 }))
        << "the pen's two footings are painted";

    std::map<EntityId, AnimalMotionTrace> zebras;
    std::vector<TrainSample> train;
    std::vector<std::string> penBreaks;
    std::map<EntityId, int32_t> boardedAtEntry;
    int32_t gainOverPen = 0;
    bool entered = false;
    bool left = false;
    uint32_t maxGaitStep = 1;
    for (auto* animal : EntityList<Animal>())
    {
        zebras[animal->id].push_back(SampleOf(0, *animal));
        if (const auto* object = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal->speciesIndex))
            maxGaitStep = std::max(maxGaitStep, (object->getSpecies().gaits.run >> 16) + 1);
    }

    for (uint32_t t = 1; t <= kTicks; t++)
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
        // 4. The first loaded pass over the pen: each rider's happiness from entry to exit.
        uint16_t car = 0;
        for (const auto* vehicle : EntityList<Vehicle>())
        {
            train.push_back({ t, car++, vehicle->getLocation(), vehicle->num_peeps });
            if (vehicle->num_peeps == 0)
                continue;
            const TileCoordsXY tile{ CoordsXY{ vehicle->x, vehicle->y } };
            if (!entered && tile == kPenEntry)
            {
                entered = true;
                for (uint8_t seat = 0; seat < vehicle->num_peeps; seat++)
                    if (const auto* guest = gameState().entities.getEntity<Guest>(vehicle->peep[seat]))
                        boardedAtEntry[guest->id] = guest->happinessTarget;
            }
            if (entered && !left && tile == kPenExit)
            {
                left = true;
                for (const auto& [id, happiness] : boardedAtEntry)
                    gainOverPen += gameState().entities.getEntity<Guest>(id)->happinessTarget - happiness;
            }
        }
    }

    const auto excitement = GetRide(result.rides.front())->ratings.excitement;
    RecordProperty("excitementGrass", grassExcitement);
    RecordProperty("excitementZebras", excitement);
    RecordProperty("riderGainOverPen", gainOverPen);
    RecordProperty("penViews", static_cast<int32_t>(pens.get(penId) == nullptr ? 0 : pens.get(penId)->stats.views));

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
            WriteTraceCsv(trace, dir + "/m18-ride-through-zebra-" + std::to_string(id.ToUnderlying()) + ".csv");
    }
    if (const auto dir = traceDir(); !dir.empty())
        writeTrain(train, dir + "/m18-ride-through-train.csv");
    EXPECT_EQ(trackViolations, "") << "2. zebras on track tiles";
    ASSERT_GT(grassExcitement, 0) << "the grass twin was rated";
    EXPECT_GT(excitement, grassExcitement) << "3. the view adds excitement";
    ASSERT_TRUE(entered && left) << "4. a loaded train crossed the pen";
    EXPECT_GT(gainOverPen, 0) << "4. riders gained happiness over the pen";
    EXPECT_EQ(teleports, "") << "5. no zebra teleports";
}
