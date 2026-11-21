/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M18 step 8 (D-2804): animals walk around the supports of track over their pen and never stand under track too low
// to clear them, housed or loose. The pen stays one pen: food and water are reachable from both sides of the line.
//
// The scenario is scripted, not ambient: zebras roam a pen a monorail crosses, one is sent to a trough on the far side
// of the line, and an escapee is driven straight at a pylon outside the pen. Every tick is traced and checked against
// the map and the recorded support paint calls (AnimalTrackInvariant.h). ZOO_MOTION_TRACE_DIR keeps the traces.

#include "AnimalTrackInvariant.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/paint/Paint.Animal.h>
#include <openrct2/zoo/entity/AnimalRoute.h>
#include <openrct2/zoo/entity/FootingLane.h>
#include <openrct2/zoo/harness/SqueezeCorridor.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr std::string_view kZebra = "zoo.animal.zebra";
    constexpr std::string_view kSteelFence = "zoo.wall.fence_steel";
    constexpr std::string_view kTroughObject = "zoo.scenery_small.water_trough";
    constexpr uint8_t kLandHeight = 14;
    constexpr int32_t kGroundZ = kLandHeight * kCoordsZStep;
    constexpr int32_t kTrackZ = kGroundZ + 48; // clears a steel fence and a zebra (D-2805)
    // An 8x8 pen (x, y 8..15) with a path along its north fence for the feed point. The monorail crosses it along
    // y = 11 from x 5 to x 18, so the pen's footings are x 11 and 15, and outside it upstream's supports on x 5, 7, 17.
    constexpr TileCoordsXY kPenFrom{ 8, 8 };
    constexpr TileCoordsXY kPenTo{ 15, 15 };
    constexpr int32_t kTrackY = 11;
    constexpr int32_t kRunFrom = 5;
    constexpr int32_t kRunTo = 18;
    constexpr TileCoordsXY kTrough{ 13, 9 };
    constexpr std::array<TileCoordsXY, 4> kZebras = { TileCoordsXY{ 9, 9 }, { 13, 13 }, { 9, 14 }, { 14, 9 } };
    constexpr TileCoordsXY kEscapeFrom{ 7, 13 };
    constexpr TileCoordsXY kEscapeTo{ 7, 9 };
    constexpr uint32_t kRoamTicks = 4800;
    constexpr uint32_t kMaxTicksToWater = 6000;
    constexpr uint32_t kEscapeTicks = 600;
    // The trace area: the pen and the run with a tile to spare.
    constexpr TileCoordsXY kAreaFrom{ 4, 6 };
    constexpr TileCoordsXY kAreaTo{ 19, 16 };
} // namespace

class ZooAnimalTrack : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kMonorail) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
        seed();
    }

    void build()
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(24, 24)
            .flatLand(kLandHeight)
            .ownAll()
            .fenceRect(kPenFrom, kPenTo, kSteelFence)
            .pathLine({ kPenFrom.x, kPenFrom.y - 1 }, { kPenTo.x, kPenFrom.y - 1 })
            .ride(kMonorail);
        for (int32_t x = kRunFrom; x <= kRunTo; x++)
            builder.track(TrackElemType::flat, { x, kTrackY }, 2, kTrackZ);
        builder.scenery(kTrough, kTroughObject);
        for (const auto& tile : kZebras)
            builder.animal(tile, kZebra);
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        tick(1);
        trackTiles = CaptureTrackTiles(kAreaFrom, kAreaTo);
        ASSERT_FALSE(trackTiles.pylons.empty()) << "the supports were painted";
    }

    std::vector<Animal*> zebras()
    {
        std::vector<Animal*> all;
        for (auto* animal : EntityList<Animal>())
            all.push_back(animal);
        return all;
    }

    // One trace per animal, `ticks` long or until `done`; `beforeTick` runs before every tick.
    std::map<EntityId, AnimalMotionTrace> record(
        uint32_t ticks, const std::function<bool()>& done, const std::function<void()>& beforeTick)
    {
        std::map<EntityId, AnimalMotionTrace> traces;
        for (auto* animal : zebras())
            traces[animal->id].push_back(SampleOf(0, *animal));
        for (uint32_t i = 1; i <= ticks && !done(); i++)
        {
            beforeTick();
            tick(1);
            for (auto* animal : zebras())
                traces[animal->id].push_back(SampleOf(i, *animal));
        }
        return traces;
    }

    std::string violationsOf(const std::map<EntityId, AnimalMotionTrace>& traces, std::string_view scenario)
    {
        std::string report;
        for (const auto& [id, trace] : traces)
        {
            if (const char* dir = std::getenv("ZOO_MOTION_TRACE_DIR"); dir != nullptr)
                WriteTraceCsv(
                    trace,
                    std::string(dir) + "/m18-" + std::string(scenario) + "-" + std::to_string(id.ToUnderlying()) + ".csv");
            const auto violations = TrackTileViolations(trace, trackTiles);
            if (!violations.empty())
                report += "animal " + std::to_string(id.ToUnderlying()) + ": " + std::to_string(violations.size())
                    + " samples, first " + violations.front() + "\n";
        }
        return report;
    }

    TrackTileMap trackTiles;
};

// The pen keeps its pylons on x 11 and 15 only; between them the zebras walk under the track.
TEST_F(ZooAnimalTrack, RoamingZebrasNeverStandOnAPylon)
{
    build();
    const auto traces = record(kRoamTicks, [] { return false; }, [this] {
        for (auto* animal : zebras())
        {
            animal->fullness = Animal::kMaxNeed;
            animal->thirst = Animal::kMaxNeed;
        }
    });
    EXPECT_EQ(violationsOf(traces, "roam"), "");
}

// A zebra south of the line walks round the pylons to the trough on the north side and drinks.
TEST_F(ZooAnimalTrack, ZebraCrossesTheLineToWaterBetweenPylons)
{
    build();
    auto* thirsty = zebras()[2];
    const auto id = thirsty->id;
    ASSERT_EQ(TileCoordsXY(CoordsXY{ thirsty->x, thirsty->y }), kZebras[2]);
    const auto traces = record(
        kMaxTicksToWater, [this, id] { return gameState().entities.getEntity<Animal>(id)->state == AnimalState::drinking; },
        [this, id] {
            for (auto* animal : zebras())
            {
                animal->fullness = Animal::kMaxNeed;
                animal->thirst = animal->id == id ? 0 : Animal::kMaxNeed;
            }
        });
    EXPECT_EQ(gameState().entities.getEntity<Animal>(id)->state, AnimalState::drinking) << "reached the trough";
    EXPECT_EQ(violationsOf(traces, "water"), "");
}

// An escaped zebra driven north along x 7 stops at the pylon on (7, 11) instead of walking through it.
TEST_F(ZooAnimalTrack, EscapeeDoesNotWalkThroughAPylon)
{
    build();
    auto result = ScriptedParkBuilder(gameState(), *context).escapee(kZebra, kEscapeFrom).finish();
    ASSERT_TRUE(result.success) << result.error;
    ASSERT_TRUE(trackTiles.pylons.contains({ kEscapeFrom.x, kTrackY })) << "upstream paints a support on (7, 11)";
    Animal* loose = nullptr;
    for (auto* animal : zebras())
        if (animal->state == AnimalState::unhoused || TileCoordsXY(CoordsXY{ animal->x, animal->y }) == kEscapeFrom)
            loose = animal;
    ASSERT_NE(loose, nullptr);
    const auto id = loose->id;
    const auto traces = record(kEscapeTicks, [] { return false; }, [this, id] {
        auto* animal = gameState().entities.getEntity<Animal>(id);
        animal->fullness = Animal::kMaxNeed;
        animal->thirst = Animal::kMaxNeed;
        animal->subState = 1;
        animal->destination = kEscapeTo.toCoordsXY().toTileCentre();
    });
    EXPECT_EQ(violationsOf({ { id, traces.at(id) } }, "escape"), "");
}

// The line does not cut the pen in two: from either side the route reaches the feed point and the trough.
TEST_F(ZooAnimalTrack, FoodAndWaterReachableFromBothSides)
{
    build();
    const auto& zoo = GetZooState(gameState());
    const auto* home = zoo.enclosures.get(zebras()[0]->enclosure);
    ASSERT_NE(home, nullptr);
    ASSERT_TRUE(home->feedPoint.has_value());
    const auto feedTile = TileCoordsXY(home->feedPoint->pathTile) + TileCoordsXY{ CoordsDirectionDelta[home->feedPoint->edge] };
    const EnclosureMapView map;
    for (const TileCoordsXY from : { TileCoordsXY{ 10, 9 }, TileCoordsXY{ 10, 14 } })
    {
        // The trough itself is walked round (D-3595): the goal is the tile beside it where an animal drinks.
        const auto drinkTile = TileCoordsXY{ TroughDrinkPoint(*home, map, kTrough, 0).spot };
        for (const auto& goal : { feedTile, drinkTile })
        {
            // Walk the route to the end: every step is one the routing allows, and it arrives.
            auto here = from;
            for (int32_t steps = 0; here != goal && steps < 64; steps++)
            {
                const auto step = NextStepToward(*home, map, here, goal);
                ASSERT_TRUE(step.has_value()) << "from " << from.x << "," << from.y << " stuck at " << here.x << ","
                                              << here.y << " for " << goal.x << "," << goal.y;
                here += TileCoordsXY{ CoordsDirectionDelta[*step] };
                if (here != goal)
                    EXPECT_FALSE(trackTiles.pylons.contains({ here.x, here.y }))
                        << "the route crosses the pylon on " << here.x << "," << here.y;
            }
            EXPECT_EQ(here, goal);
        }
    }
}

// ---- M18 review P1-C: a climb across a narrow pen ----
namespace
{
    constexpr std::string_view kJuniorCoaster = "rct2.ride.zldb";
    // A 3-wide pen (x 8..10, y 8..14); a junior coaster climbs across it along y = 11, every pen tile of the line a
    // slope piece with a support. The feed point's path runs along the south fence and the trough is south too; the
    // thirsty zebra starts north of the line.
    constexpr TileCoordsXY kNarrowFrom{ 8, 8 };
    constexpr TileCoordsXY kNarrowTo{ 10, 14 };
    constexpr size_t kNarrowTiles = 21;
    constexpr int32_t kClimbY = 11;
    constexpr TileCoordsXY kClimbStart{ 7, kClimbY };
    constexpr std::array<TrackElemType, 5> kClimb = { TrackElemType::flatToUp25, TrackElemType::up25, TrackElemType::up25,
                                                      TrackElemType::up25, TrackElemType::up25ToFlat };
    constexpr TileCoordsXY kFarTrough{ 9, 13 };
    constexpr TileCoordsXY kNearZebra{ 9, 9 };
    constexpr TileCoordsXY kNarrowAreaFrom{ 6, 7 };
    constexpr TileCoordsXY kNarrowAreaTo{ 13, 16 };
} // namespace

class ZooAnimalTrackNarrow : public ZooAnimalTrack
{
protected:
    void buildNarrow()
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(24, 24)
            .flatLand(kLandHeight)
            .ownAll()
            .fenceRect(kNarrowFrom, kNarrowTo, kSteelFence)
            .pathLine({ kNarrowFrom.x, kNarrowTo.y + 1 }, { kNarrowTo.x, kNarrowTo.y + 1 })
            .ride(kJuniorCoaster)
            .trackRun(kClimb, kClimbStart, 2, kTrackZ)
            .scenery(kFarTrough, kTroughObject)
            .animal(kNearZebra, kZebra);
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        tick(1);
        trackTiles = CaptureTrackTiles(kNarrowAreaFrom, kNarrowAreaTo);
        const auto& pens = GetZooState(gameState()).enclosures.all();
        ASSERT_EQ(pens.size(), 1u);
        ASSERT_EQ(pens.front().tiles.size(), kNarrowTiles) << "the climb clears the pen, so it stays one pen";
    }

    static std::string lowTrackViolations(const std::map<EntityId, AnimalMotionTrace>& traces, const TrackTileMap& map)
    {
        std::string report;
        for (const auto& [id, trace] : traces)
            for (const auto& v : TrackTileViolations(trace, map))
                if (v.find("low track") != std::string::npos)
                    report += v + "; ";
        return report;
    }
};

// The climb's supports stand on every pen tile of the line, so a route round them does not exist; the zebra squeezes
// past a pylon to drink rather than going without, and never stands under low track.
TEST_F(ZooAnimalTrackNarrow, ZebraReachesWaterAcrossAClimb)
{
    buildNarrow();
    const auto* home = &GetZooState(gameState()).enclosures.all().front();
    ASSERT_TRUE(home->feedPoint.has_value());
    const auto feedTile = TileCoordsXY(home->feedPoint->pathTile) + TileCoordsXY{ CoordsDirectionDelta[home->feedPoint->edge] };
    const EnclosureMapView map;
    for (const auto& goal : { feedTile, kFarTrough })
        EXPECT_TRUE(NextStepToward(*home, map, kNearZebra, goal).has_value())
            << "no route from the north side to " << goal.x << "," << goal.y;

    const auto id = zebras().front()->id;
    const auto traces = record(
        kMaxTicksToWater, [this, id] { return gameState().entities.getEntity<Animal>(id)->state == AnimalState::drinking; },
        [this, id] {
            auto* animal = gameState().entities.getEntity<Animal>(id);
            animal->fullness = Animal::kMaxNeed;
            animal->thirst = 0;
        });
    EXPECT_EQ(gameState().entities.getEntity<Animal>(id)->state, AnimalState::drinking) << "reached the trough";
    EXPECT_EQ(lowTrackViolations(traces, trackTiles), "");
    if (const char* dir = std::getenv("ZOO_MOTION_TRACE_DIR"); dir != nullptr)
        WriteTraceCsv(traces.at(id), std::string(dir) + "/m18-narrow-climb.csv");
}

// Footings are where supports paint: on the pen, every recorded support tile is a footing the animals route round
// and every footing tile has a support painted (no invisible obstacles), for the monorail run and for the climb.
TEST_F(ZooAnimalTrackNarrow, FootingsAreWhereSupportsPaint)
{
    for (const bool climb : { false, true })
    {
        if (climb)
            buildNarrow();
        else
            build();
        const auto& pen = GetZooState(gameState()).enclosures.all().front();
        const EnclosureMapView map;
        std::set<std::pair<int32_t, int32_t>> footings;
        std::set<std::pair<int32_t, int32_t>> painted;
        for (const auto& tile : pen.tiles)
        {
            if (map.contents(tile).hasFooting)
                footings.insert({ tile.x, tile.y });
            if (trackTiles.pylons.contains({ tile.x, tile.y }))
                painted.insert({ tile.x, tile.y });
        }
        EXPECT_FALSE(painted.empty()) << (climb ? "climb" : "monorail");
        EXPECT_EQ(footings, painted) << (climb ? "climb" : "monorail");
    }
}

// D-2827: squeezing past a footing, the zebra walks round the pylon, never through it. Ground truth is the support's
// painted bounding box; the zebra keeps its footprint plus half its body from it, and still drinks.
class ZooAnimalSqueeze : public ZooAnimalTrackNarrow
{
protected:
    void buildCorridor()
    {
        ScriptedParkBuilder builder(gameState(), *context);
        auto result = BuildSqueezeCorridor(builder).finish();
        ASSERT_TRUE(result.success) << result.error;
        tick(1);
        anchors = CaptureSupportAnchors({ kCorridorFrom.x - 2, kCorridorFrom.y }, { kCorridorTo.x + 2, kCorridorTo.y });
        trackTiles = CaptureTrackTiles({ kCorridorFrom.x - 2, kCorridorFrom.y }, { kCorridorTo.x + 2, kCorridorTo.y });
        ASSERT_TRUE(anchors.contains({ kSqueezeFooting.x, kSqueezeFooting.y })) << "the climb paints a pylon on 9,11";
        ASSERT_TRUE(EnclosureMapView().contents(kSqueezeFooting).hasFooting);
    }

    SupportAnchors anchors;
};

TEST_F(ZooAnimalSqueeze, ZebraWalksRoundThePylonToDrink)
{
    buildCorridor();
    const auto& pylon = anchors.at({ kSqueezeFooting.x, kSqueezeFooting.y });
    EXPECT_LE(pylon.halfExtent, kPylonHalfExtent) << "the lane's pylon half-width covers the painted footprint";
    EXPECT_EQ(
        CoordsXY(pylon.position - kSqueezeFooting.toCoordsXY()),
        EnclosureMapView().contents(kSqueezeFooting).footingAnchor)
        << "the walk avoids the anchor the support paints at";

    auto* zebra = zebras().front();
    const auto id = zebra->id;
    const auto* species = context->GetObjectManager().GetLoadedObject<AnimalObject>(zebra->speciesIndex);
    ASSERT_NE(species, nullptr);
    const auto traces = record(
        kMaxTicksToWater, [this, id] { return gameState().entities.getEntity<Animal>(id)->state == AnimalState::drinking; },
        [this, id] {
            auto* animal = gameState().entities.getEntity<Animal>(id);
            animal->fullness = Animal::kMaxNeed;
            animal->thirst = 0;
        });
    const auto& trace = traces.at(id);
    if (const char* dir = std::getenv("ZOO_MOTION_TRACE_DIR"); dir != nullptr)
        WriteTraceCsv(trace, std::string(dir) + "/m18-squeeze.csv");
    EXPECT_EQ(gameState().entities.getEntity<Animal>(id)->state, AnimalState::drinking) << "reached the trough";
    const bool crossed = std::any_of(trace.begin(), trace.end(), [](const AnimalMotionSample& s) {
        return TileCoordsXY(CoordsXY{ s.position.x, s.position.y }) == kSqueezeFooting;
    });
    EXPECT_TRUE(crossed) << "crossed the footing tile";
    std::string report;
    for (const auto& v : FootingClearanceViolations(trace, anchors, BodyHalfWidth(species->getSpecies().standingHeight)))
        report += v + "; ";
    EXPECT_EQ(report, "");
    EXPECT_EQ(lowTrackViolations(traces, trackTiles), "");
}

// M18 review of D-2827: the body-only sort box is for a pen's footings, where the lane keeps the animal clear of the
// pylon. An escapee beside track outside a pen keeps its footprint box.
TEST_F(ZooAnimalSqueeze, EscapeeBesideTrackOutsideAPenKeepsItsFootprintBox)
{
    constexpr TileCoordsXY kOutside{ 8, 11 }; // the climb's up25, west of the corridor
    ScriptedParkBuilder builder(gameState(), *context);
    // A second zebra, the newest, is the one let loose; the first keeps the corridor a pen.
    auto result = BuildSqueezeCorridor(builder).animal({ 9, 14 }, kZebra).escapee(kZebra, kOutside).finish();
    ASSERT_TRUE(result.success) << result.error;
    tick(1);
    ASSERT_FALSE(GetZooState(gameState()).enclosures.findByTile(kOutside).has_value());
    EXPECT_TRUE(StandsBesideFooting(kSqueezeFooting)) << "the corridor's footing";
    EXPECT_FALSE(StandsBesideFooting(kOutside)) << "track outside the pen";
    for (auto* animal : EntityList<Animal>())
    {
        if (animal->isHoused())
            continue;
        const TileCoordsXY tile{ CoordsXY{ animal->x, animal->y } };
        const auto* species = context->GetObjectManager().GetLoadedObject<AnimalObject>(animal->speciesIndex);
        ASSERT_NE(species, nullptr);
        const auto box = AnimalBoundBox(species->getSpecies(), animal->z, StandsBesideFooting(tile));
        EXPECT_EQ(box.length.x, 24) << "the escapee on " << tile.x << "," << tile.y << " keeps its footprint box";
    }
}
