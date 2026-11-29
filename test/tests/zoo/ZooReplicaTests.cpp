/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Replica v1 (data/zoo/replica/bronx-v1.json, written by tools/zoo-layout/make_replica.py): the Bronx Zoo on its OSM paths,
// water and zone outlines. One build serves every test (SetUpTestSuite): the suite builds the park once and each test reads
// the map it left behind, so the whole suite costs about one build. Pens keep their v0 species and are each one enclosure,
// every gate, house door and kiosk joins the entrance by a z-aware walk (a bridge deck that meets its landings at the wrong
// height cuts the walk), the two bridges cross the Bronx River, Wild Asia and Bison Range reach their published area, and
// pens on hillsides carry trees. The 30-day run is ZooReplicaLong, skipped unless ZOO_LONG_TESTS=1.

#include "LayoutReachability.h"
#include "LayoutSlopeChecks.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/world/tile_element/SmallSceneryElement.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutInternal.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <optional>
#include <set>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    namespace fs = std::filesystem;
    using Clock = std::chrono::steady_clock;

    // Fewer pens than this means the generator lost zones; v1 holds about forty.
    constexpr size_t kMinPens = 30;
    // Pens with a fence on a slope: nearly all of v1's, so a floor of 20 says "most", not "all"; flat terracing again would
    // take it to 0.
    constexpr size_t kMinHillsidePens = 20;
    constexpr size_t kMinDecks = 2;
    // The published areas of the two big zones (REFERENCE section 4): Wild Asia 38 acres, Bison Range about 800 tiles; 40.5
    // tiles an acre; a zone counts as reached at 85%.
    constexpr double kTilesPerAcre = 40.5;
    constexpr double kWildAsiaTiles = 38 * kTilesPerAcre;
    constexpr double kBisonTiles = 800;
    constexpr double kReachedShare = 0.85;
    // Trees on the map outside the pens: the layout strews about 700 over its woods, lawns and plazas.
    constexpr size_t kMinWoodsItems = 500;
    constexpr uint32_t kLongDays = 30;

    std::string ReplicaPath()
    {
        return std::string(ZOO_SOURCE_DATA_DIR) + "/replica/bronx-v1.json";
    }

    std::string FrozenV0Path()
    {
        return std::string(ZOO_TEST_DATA_DIR) + "/layouts/bronx-v0.json";
    }

    std::string Describe(const std::string& file, const std::vector<LayoutError>& errors)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + FormatLayoutError(file, error);
        return text;
    }

    std::vector<TileCoordsXY> TilesOf(const LayoutPen& pen)
    {
        std::vector<TileCoordsXY> tiles;
        for (const auto& rect : pen.rects)
            for (int32_t y = rect.y0; y <= rect.y1; y++)
                for (int32_t x = rect.x0; x <= rect.x1; x++)
                    tiles.emplace_back(x, y);
        std::sort(tiles.begin(), tiles.end(), TileOrder{});
        tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
        return tiles;
    }

    // The pen's animals as sorted (species, count) pairs, so two pens compare by what they hold.
    std::vector<std::pair<std::string, uint32_t>> StockOf(const LayoutPen& pen)
    {
        std::vector<std::pair<std::string, uint32_t>> stock;
        for (const auto& animals : pen.animals)
            stock.emplace_back(animals.species, animals.count);
        std::sort(stock.begin(), stock.end());
        return stock;
    }

    bool HasPath(const TileCoordsXY& tile)
    {
        for ([[maybe_unused]] const auto* path : TileElementsView<PathElement>(tile))
            return true;
        return false;
    }

    // Direction: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
    TileCoordsXY Across(const TileCoordsXY& tile, Direction edge)
    {
        constexpr TileCoordsXY kStep[4] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };
        return { tile.x + kStep[edge].x, tile.y + kStep[edge].y };
    }

    // The pen's centre, in tiles.
    std::pair<double, double> CentreOf(const std::vector<TileCoordsXY>& tiles)
    {
        double x = 0;
        double y = 0;
        for (const auto& tile : tiles)
        {
            x += tile.x;
            y += tile.y;
        }
        return { x / static_cast<double>(tiles.size()), y / static_cast<double>(tiles.size()) };
    }

    size_t SceneryOn(const std::vector<TileCoordsXY>& tiles)
    {
        size_t count = 0;
        for (const auto& tile : tiles)
            for ([[maybe_unused]] const auto* item : TileElementsView<SmallSceneryElement>(tile))
                count++;
        return count;
    }

    bool IsSloped(const TileCoordsXY& tile)
    {
        return MapGetSurfaceElementAt(tile)->getSlope() != 0;
    }

    // The Bronx River is the two biggest water bodies (above and below the twin dams); the rest are ponds and the lake.
    std::vector<std::set<std::pair<int32_t, int32_t>>> RiverBodies(const ParkLayout& layout)
    {
        std::vector<std::set<std::pair<int32_t, int32_t>>> bodies;
        for (const auto& body : layout.water)
        {
            std::set<std::pair<int32_t, int32_t>> tiles;
            for (const auto& tile : Zoo::Layout::Detail::WaterTiles(body, layout.width, layout.height))
                tiles.insert({ tile.x, tile.y });
            bodies.push_back(std::move(tiles));
        }
        std::sort(bodies.begin(), bodies.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
        bodies.resize(std::min<size_t>(bodies.size(), 2));
        return bodies;
    }

    int64_t Millis(Clock::time_point from, Clock::time_point to)
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(to - from).count();
    }
} // namespace

class ZooReplica : public testing::Test
{
protected:
    inline static std::unique_ptr<IContext> sContext;
    inline static ParsedLayout sV1;
    inline static ParsedLayout sV0;
    inline static std::optional<LayoutBuildResult> sBuilt;
    inline static int64_t sBuildMs = 0;

    static void SetUpTestSuite()
    {
        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;
        sContext = CreateContext();
        ASSERT_TRUE(sContext->Initialise());
        sV1 = ParseLayoutFile(ReplicaPath());
        sV0 = ParseLayoutFile(FrozenV0Path());
        if (!sV1.errors.empty() || !CheckLayoutObjects(sV1.layout, sContext->GetObjectRepository()).empty())
            return;
        const auto start = Clock::now();
        sBuilt = BuildLayoutPark(getGameState(), *sContext, sV1.layout);
        sBuildMs = Millis(start, Clock::now());
        std::printf("[ replica ] build %lld ms\n", static_cast<long long>(sBuildMs));
        gameStateUpdateLogic(); // the registry sees the pens after one tick
    }

    static void TearDownTestSuite()
    {
        sBuilt.reset();
        sContext.reset();
    }

    void SetUp() override
    {
        ASSERT_TRUE(sV1.errors.empty()) << Describe("bronx-v1.json", sV1.errors);
        ASSERT_TRUE(sV0.errors.empty()) << Describe("bronx-v0.json", sV0.errors);
        const auto objectErrors = CheckLayoutObjects(sV1.layout, sContext->GetObjectRepository());
        ASSERT_TRUE(objectErrors.empty()) << Describe("bronx-v1.json", objectErrors);
        ASSERT_TRUE(sBuilt.has_value());
        ASSERT_TRUE(sBuilt->success()) << sBuilt->errorPath << ": " << sBuilt->park.error;
    }

    static const ParkLayout& layout()
    {
        return sV1.layout;
    }

    // The v1 pens whose centre lies in the box, with their tiles.
    static size_t TilesInBox(double x0, double y0, double x1, double y1)
    {
        size_t total = 0;
        for (const auto& pen : layout().pens)
        {
            const auto tiles = TilesOf(pen);
            const auto [cx, cy] = CentreOf(tiles);
            if (cx >= x0 && cx <= x1 && cy >= y0 && cy <= y1)
                total += tiles.size();
        }
        return total;
    }
};

TEST_F(ZooReplica, BronxV1EveryPenKeepsItsSpeciesAndIsOneEnclosure)
{
    ASSERT_GE(layout().pens.size(), kMinPens);

    // Each frozen v0 pen, the empty ones too, lies inside exactly one v1 pen that holds the same animals. Two pens moved on
    // purpose in M29b (generator tables.MOVED_FROM_V0): the v0 tiger rect and deer rect ran to x63, mostly in the Wild Asia box,
    // so the tigers stood beside the elephants. Their v0 rects (first corners below) are not pens in v1; the tigers are.
    const std::vector<std::pair<int32_t, int32_t>> movedFromV0{ { 55, 61 }, { 55, 54 } };
    for (const auto& old : sV0.layout.pens)
    {
        const auto oldTiles = TilesOf(old);
        if (std::find(movedFromV0.begin(), movedFromV0.end(), std::pair{ old.rects.front().x0, old.rects.front().y0 })
            != movedFromV0.end())
            continue;
        std::vector<const LayoutPen*> touching;
        for (const auto& pen : layout().pens)
        {
            const auto tiles = TilesOf(pen);
            if (std::any_of(oldTiles.begin(), oldTiles.end(), [&](const TileCoordsXY& t) {
                    return std::binary_search(tiles.begin(), tiles.end(), t, TileOrder{});
                }))
                touching.push_back(&pen);
        }
        const auto where = std::to_string(oldTiles.front().x) + "," + std::to_string(oldTiles.front().y);
        ASSERT_EQ(touching.size(), 1u) << "the v0 pen at " << where << " touches " << touching.size() << " v1 pens";
        const auto tiles = TilesOf(*touching.front());
        EXPECT_TRUE(std::includes(tiles.begin(), tiles.end(), oldTiles.begin(), oldTiles.end(), TileOrder{}))
            << "the v0 pen at " << where << " is not inside its v1 pen";
        EXPECT_EQ(StockOf(*touching.front()), StockOf(old)) << "the pen at " << where << " changed its animals";
    }

    // BuildLayoutPark has already read every pen, empty ones too, back as one enclosure of exactly its tiles (D-3706). The
    // registry only knows pens that hold animals, so those are checked again here.
    const auto& registry = GetZooState(getGameState()).enclosures;
    size_t populated = 0;
    for (const auto& pen : layout().pens)
    {
        if (pen.animals.empty())
            continue;
        populated++;
        const auto tiles = TilesOf(pen);
        const auto id = registry.findByTile(tiles.front());
        ASSERT_TRUE(id.has_value()) << "no enclosure at " << tiles.front().x << "," << tiles.front().y;
        const auto* enclosure = registry.get(*id);
        ASSERT_NE(enclosure, nullptr);
        EXPECT_EQ(enclosure->tiles, tiles) << "the pen at " << tiles.front().x << "," << tiles.front().y
                                           << " must be one enclosure of exactly its tiles";
    }
    EXPECT_EQ(registry.all().size(), populated);
    EXPECT_GT(populated, 0u);
}

TEST_F(ZooReplica, BronxV1EveryGateHouseAndShopIsReachableFromTheEntrance)
{
    ASSERT_TRUE(layout().entrance.has_value());
    const auto front = Across(layout().entrance->tile, layout().entrance->facing);
    ASSERT_TRUE(HasPath(front));
    const auto reached = ReachableTiles(front); // z-aware: a ramp or a deck counts only where its heights meet
    const auto isReached = [&](const TileCoordsXY& t) { return reached.contains({ t.x, t.y }); };

    for (const auto& pen : layout().pens)
    {
        const auto tiles = TilesOf(pen);
        if (pen.door.has_value())
        {
            // A walk-through net pen has no gate: a path runs through it.
            EXPECT_TRUE(std::any_of(tiles.begin(), tiles.end(), isReached))
                << "no path from the entrance reaches the net pen at " << tiles.front().x << "," << tiles.front().y;
            continue;
        }
        ASSERT_TRUE(pen.gate.has_value()) << "a replica pen without a gate at " << tiles.front().x << "," << tiles.front().y;
        EXPECT_TRUE(isReached(Across(pen.gate->tile, pen.gate->edge)))
            << "the gate at " << pen.gate->tile.x << "," << pen.gate->tile.y << " is not reached by the path network";
    }
    for (const auto& house : layout().houses)
    {
        const auto doors = Zoo::Layout::Detail::DoorsOf(house);
        EXPECT_TRUE(isReached(Across(doors.entrance, house.facing)))
            << "the entrance of the house at " << house.tile.x << "," << house.tile.y << " has no path the entrance can reach";
        EXPECT_TRUE(isReached(Across(doors.exit, house.facing)))
            << "the exit of the house at " << house.tile.x << "," << house.tile.y << " has no path the entrance can reach";
    }
    for (const auto& shop : layout().shops)
        EXPECT_TRUE(isReached(Across(shop.tile, shop.facing)))
            << "the shop at " << shop.tile.x << "," << shop.tile.y << " faces a path the entrance cannot reach";
}

TEST_F(ZooReplica, BronxV1BridgesCrossTheBronxRiver)
{
    ASSERT_TRUE(layout().entrance.has_value());
    const auto front = Across(layout().entrance->tile, layout().entrance->facing);
    const auto start = PathNodesAt(front);
    ASSERT_FALSE(start.empty());
    const auto walk = ReachableFrom(start.front());
    const auto tilesReached = ReachableTiles(front);
    const auto river = RiverBodies(layout());
    ASSERT_EQ(river.size(), 2u) << "the layout lost a river body";

    // Every body of the layout: a deck may also cross one of the northern ponds (M29b), but never two bodies at once.
    std::vector<std::set<std::pair<int32_t, int32_t>>> allBodies;
    for (const auto& body : layout().water)
    {
        std::set<std::pair<int32_t, int32_t>> tiles;
        for (const auto& tile : Zoo::Layout::Detail::WaterTiles(body, layout().width, layout().height))
            tiles.insert({ tile.x, tile.y });
        allBodies.push_back(std::move(tiles));
    }

    size_t decks = 0, riverDecks = 0;
    for (const auto& run : layout().paths)
    {
        if (!run.bridge.has_value())
            continue;
        decks++;
        const auto tiles = Zoo::Layout::Detail::RunTiles(run);
        const auto where = std::to_string(run.from.x) + "," + std::to_string(run.from.y);
        ASSERT_GE(tiles.size(), 2u);
        // The deck is over water, and every wet tile under it belongs to one body: the Bronx River, or a northern pond.
        size_t wet = 0;
        std::set<size_t> bodiesCrossed;
        bool overRiver = false;
        for (const auto& t : tiles)
        {
            if (MapGetSurfaceElementAt(t)->getWaterHeight() == 0)
                continue;
            wet++;
            for (size_t i = 0; i < allBodies.size(); i++)
                if (allBodies[i].contains({ t.x, t.y }))
                    bodiesCrossed.insert(i);
            overRiver |= std::any_of(river.begin(), river.end(), [&](const auto& body) { return body.contains({ t.x, t.y }); });
        }
        EXPECT_LE(bodiesCrossed.size(), 1u) << "the deck at " << where << " crosses more than one body of water";
        if (overRiver)
            riverDecks++;
        EXPECT_GT(wet, 0u) << "the deck at " << where << " crosses no water";
        // Every deck tile is walked at the deck's own height: it is joined to its landings there, not by some other path.
        for (const auto& tile : tiles)
        {
            const auto nodes = PathNodesAt(tile);
            EXPECT_TRUE(std::any_of(nodes.begin(), nodes.end(), [&](const PathNode& n) {
                return n.baseHeight == run.bridge->height && walk.contains(n);
            })) << "the deck tile "
                << tile.x << "," << tile.y << " of the bridge at " << where << " is not walked at height " << run.bridge->height;
        }
        // And both landings, the tiles just past each end, are on the network too.
        const auto a = tiles.front();
        const auto b = tiles.back();
        const TileCoordsXY step{ (b.x > a.x) - (b.x < a.x), (b.y > a.y) - (b.y < a.y) };
        for (const auto& landing : { TileCoordsXY{ a.x - step.x, a.y - step.y }, TileCoordsXY{ b.x + step.x, b.y + step.y } })
        {
            EXPECT_TRUE(tilesReached.contains({ landing.x, landing.y }))
                << "the landing " << landing.x << "," << landing.y << " of the bridge at " << where << " is not reachable";
            EXPECT_EQ(MapGetSurfaceElementAt(landing)->getWaterHeight(), 0)
                << "the landing " << landing.x << "," << landing.y << " of the bridge at " << where << " is under water";
        }
    }
    EXPECT_GE(decks, kMinDecks);
    EXPECT_GE(riverDecks, kMinDecks) << "the Bronx River keeps its two crossings";
}

// A pen's scatter block is planned against the tiles the loader leaves free (laid-out foliage, water, the pool, a walk-through
// path, the gate). A generator that salts its seed against the wrong free set leaves the pen bare: every pen with a scatter
// block holds at least one of its scatter items.
TEST_F(ZooReplica, BronxV1EveryPenWithScatterHoldsAScatterItem)
{
    auto& objects = sContext->GetObjectManager();
    size_t withScatter = 0;
    for (const auto& pen : layout().pens)
    {
        if (!pen.scatter.has_value())
            continue;
        withScatter++;
        std::set<ObjectEntryIndex> entries;
        for (const auto& object : pen.scatter->objects)
            entries.insert(objects.GetLoadedObjectEntryIndex(object.id));
        size_t placed = 0;
        const auto tiles = TilesOf(pen);
        for (const auto& tile : tiles)
            for (const auto* item : TileElementsView<SmallSceneryElement>(tile))
                placed += entries.contains(item->getEntryIndex()) ? 1 : 0;
        EXPECT_GE(placed, 1u) << "the pen at " << tiles.front().x << "," << tiles.front().y << " has a scatter block but none of its items";
    }
    EXPECT_GE(withScatter, kMinPens);
}

TEST_F(ZooReplica, BronxV1WildAsiaAndBisonReachTheirPublishedArea)
{
    // Pens carry no zone, so a zone is the pens whose centre lies in its boxes (the zone outline grown to the zoo edge at
    // x = 96). The boxes keep clear of the pens of neighbouring zones; a stray pen could only add tiles, not hide a lack.
    const auto wildAsia = TilesInBox(58, 51, 96, 140);
    const auto bison = TilesInBox(50, 17, 96, 50);
    std::printf("[ replica ] Wild Asia %zu of %.0f tiles, Bison Range %zu of %.0f\n", wildAsia, kWildAsiaTiles, bison, kBisonTiles);
    EXPECT_GE(static_cast<double>(wildAsia), kReachedShare * kWildAsiaTiles);
    EXPECT_GE(static_cast<double>(bison), kReachedShare * kBisonTiles);
}

TEST_F(ZooReplica, BronxV1HasWoodsAndNoBareSlopedPens)
{
    std::set<std::pair<int32_t, int32_t>> inPens;
    for (const auto& pen : layout().pens)
        for (const auto& tile : TilesOf(pen))
            inPens.insert({ tile.x, tile.y });

    size_t woods = 0;
    const auto size = getGameState().mapSize;
    for (int32_t y = 0; y < size.y; y++)
        for (int32_t x = 0; x < size.x; x++)
            if (!inPens.contains({ x, y }))
                woods += SceneryOn({ TileCoordsXY{ x, y } });
    std::printf("[ replica ] %zu trees outside the pens\n", woods);
    EXPECT_GE(woods, kMinWoodsItems);

    // A pen on a hillside holds trees (its own scatter, since habitat foliage needs flat ground), so no sloped pen is bare.
    for (const auto& pen : layout().pens)
    {
        const auto tiles = TilesOf(pen);
        if (!std::any_of(tiles.begin(), tiles.end(), IsSloped))
            continue;
        EXPECT_GT(SceneryOn(tiles), 0u) << "the sloped pen at " << tiles.front().x << "," << tiles.front().y << " is bare";
    }
}

// Pens follow the terrain (M25b, D-3714), so some of the fence runs across slopes. The gate edge stays flat (a gate has no
// sloped frame), and no fence climbs more than the one step the sloped sprites cover.
TEST_F(ZooReplica, BronxV1PensStandOnSlopesWithFlatGatesAndOneStepFences)
{
    size_t hillsidePens = 0;
    for (const auto& pen : layout().pens)
    {
        const auto where = std::to_string(pen.rects.front().x0) + "," + std::to_string(pen.rects.front().y0);
        hillsidePens += SlopedFenceEdges(pen) > 0 ? 1 : 0;
        EXPECT_LE(SteepestFenceEdge(pen), 1) << "a fence of the pen at " << where << " climbs more than one step";
        if (pen.door.has_value())
            continue;
        ASSERT_TRUE(pen.gate.has_value());
        EXPECT_EQ(EdgeRiseSteps(pen.gate->tile, pen.gate->edge), 0) << "the gate of the pen at " << where << " is on a slope";
    }
    std::printf("[ replica ] %zu of %zu pens have a fence on a slope\n", hillsidePens, layout().pens.size());
    EXPECT_GE(hillsidePens, kMinHillsidePens) << "the replica should no longer be terraced flat";
}

// The 30-day run of v1, only with ZOO_LONG_TESTS=1: the housing check on every tick, no animal dies. Prints the build and
// save time and the milliseconds of each day.
class ZooReplicaLong : public ZooTestFixture
{
protected:
    fs::path scratch() const
    {
        return fs::temp_directory_path() / ("zoo-replica-long-" + std::to_string(::getpid()));
    }

    void SetUp() override
    {
        const char* value = std::getenv("ZOO_LONG_TESTS");
        if (value == nullptr || std::string_view(value) != "1")
            GTEST_SKIP() << "the replica thirty-day run needs ZOO_LONG_TESTS=1";
        ZooTestFixture::SetUp();
        fs::remove_all(scratch());
        fs::create_directories(scratch());
    }

    void TearDown() override
    {
        if (context)
        {
            fs::remove_all(scratch());
            ZooTestFixture::TearDown();
        }
    }
};

TEST_F(ZooReplicaLong, BronxV1ThirtyDaysNoDeaths)
{
    const auto parkPath = (scratch() / "bronx-v1.park").string();
    const auto buildStart = Clock::now();
    const auto errors = WriteLayoutPark(*context, ReplicaPath(), parkPath);
    ASSERT_TRUE(errors.empty()) << Describe("bronx-v1.json", errors);
    std::printf("[ replica ] build and save %lld ms\n", static_cast<long long>(Millis(buildStart, Clock::now())));

    ZooSimConfig config;
    config.source = parkPath;
    config.days = kLongDays;
    config.check = true;
    std::vector<int64_t> dayMs;
    auto dayStart = Clock::now();
    int32_t lastDay = -1;
    config.traceSink = [&](GameState_t& state) {
        const auto day = static_cast<int32_t>(state.date.GetDay());
        if (lastDay >= 0 && day != lastDay)
        {
            dayMs.push_back(Millis(dayStart, Clock::now()));
            dayStart = Clock::now();
        }
        lastDay = day;
    };
    const auto simStart = Clock::now();
    const auto result = RunZooSim(*context, config);
    ASSERT_TRUE(result.success) << result.error;
    std::printf("[ replica ] %u days in %lld ms; ms per day:", kLongDays, static_cast<long long>(Millis(simStart, Clock::now())));
    for (const auto ms : dayMs)
        std::printf(" %lld", static_cast<long long>(ms));
    std::printf("\n");

    EXPECT_EQ(result.violationCount, 0u) << (result.violations.empty() ? "" : result.violations.front());
    ASSERT_FALSE(result.daily.empty());
    for (const auto& sample : result.daily)
    {
        EXPECT_EQ(sample.unhousedAnimals, 0u) << "day " << sample.day;
        EXPECT_EQ(sample.deaths, 0u) << "day " << sample.day;
    }
    const auto& last = result.daily.back();
    std::printf("[ replica ] day %u: %u animals, %u deaths, %u guests, cash %lld\n", last.day, last.animals, last.deaths,
        last.guestsInPark, static_cast<long long>(last.cash));
}
