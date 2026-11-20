/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M18 step 7 (D-2804): over a pen, in a zoo park, track supports stand on every 4th tile of a straight run plus turns
// and slopes; everywhere else, and in every upstream park, every support paints as before.
//
// Upstream already paints a straight run's supports on alternate tiles only (TrackPaintUtilShouldPaintSupports: tiles
// whose x and y have the same parity), so footings are the tiles where x - y is a multiple of 4: every other one of
// upstream's. On the run along y = 10 upstream paints x 6, 8, 10, 12 and 14; over the pen (x 8..13) only x 10 stays.
//
// The checks read the paint calls the tile painter actually makes (PaintCallRecorder), not the footing predicate:
// a support counts as painted when an image is emitted from support painting on that tile, and it must reach down
// to the ground under the track.

#include "SaveReloadCheck.h"
#include "SupportPaintCapture.h"
#include "ZooTestFixture.h"

#include <openrct2/zoo/ZooModule.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/SmallSceneryElement.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/enclosure/ServiceOnFootings.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

#include <map>
#include <set>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr uint8_t kLandHeight = 14;
    constexpr int32_t kGroundZ = kLandHeight * kCoordsZStep;
    constexpr int32_t kTrackZ = kGroundZ + 48; // clears a wooden fence and a zebra (D-2805)
    // The pen is x 8..13, y 8..13; the track crosses it along y = 10, from x 6 to x 15.
    constexpr TileCoordsXY kPenFrom{ 8, 8 };
    constexpr TileCoordsXY kPenTo{ 13, 13 };
    constexpr int32_t kTrackY = 10;
    constexpr int32_t kRunFrom = 6;
    constexpr int32_t kRunTo = 15;
    constexpr TileCoordsXY kInside{ 10, 12 };

    // Tile x on the run to the lowest z of a support image painted there; tiles with none are absent.
    using RunSupports = std::map<int32_t, int32_t>;
} // namespace

class ZooFootings : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kMonorail) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
    }

    // A straight monorail run along y = 10. `zoo`: a zoo park; `pen`: fence the pen; `animals`: put zebras in it.
    void build(bool zoo, bool pen, bool animals)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(24, 24).flatLand(kLandHeight).ownAll();
        if (!zoo)
            builder.unloadSpecies(ScriptedParkBuilder::kEverySpeciesObject);
        if (pen)
            builder.fenceRect(kPenFrom, kPenTo);
        builder.ride(kMonorail);
        for (int32_t x = kRunFrom; x <= kRunTo; x++)
            builder.track(TrackElemType::flat, { x, kTrackY }, 2, kTrackZ);
        if (animals)
            builder.animal(kInside).animal({ 11, 9 });
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        tick(1); // the zoo tick registers the pen
    }

    // The pen and a trough on each of `troughs` first, then the monorail run over them: building the trough on a
    // footing after the track is refused (M19), so a trough that stands on one is the old-save case (D-2908).
    void buildWithTroughs(std::initializer_list<TileCoordsXY> troughs)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(24, 24).flatLand(kLandHeight).ownAll().fenceRect(kPenFrom, kPenTo);
        for (const auto& tile : troughs)
            builder.scenery(tile, "zoo.scenery_small.water_trough");
        builder.ride(kMonorail);
        for (int32_t x = kRunFrom; x <= kRunTo; x++)
            builder.track(TrackElemType::flat, { x, kTrackY }, 2, kTrackZ);
        builder.animal(kInside);
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        tick(1);
    }

    size_t troughsOn(const TileCoordsXY& tile)
    {
        size_t count = 0;
        for (const auto* scenery : TileElementsView<SmallSceneryElement>(tile))
            count += scenery->isGhost() ? 0 : 1;
        return count;
    }

    // Paints each tile of the run in a session that records its paint calls; returns where supports were painted.
    RunSupports paintRun()
    {
        RunSupports bases;
        for (const auto& [tile, z] : CaptureSupportBases({ kRunFrom, kTrackY }, { kRunTo, kTrackY }))
            bases[tile.first] = z;
        return bases;
    }

    static std::set<int32_t> tilesOf(const RunSupports& bases)
    {
        std::set<int32_t> tiles;
        for (const auto& [x, z] : bases)
            tiles.insert(x);
        return tiles;
    }

    // Upstream's supports on the run: x 6..15 with x even, since y = 10 is even.
    static std::set<int32_t> upstreamSupports()
    {
        return { 6, 8, 10, 12, 14 };
    }
};

// Over the pen only the footing on x 10 keeps its support; outside the pen x 6 and 14 keep theirs.
TEST_F(ZooFootings, MonorailOverAPenPaintsSupportsOnlyOnFootings)
{
    build(true, true, true);
    const auto bases = paintRun();
    EXPECT_EQ(tilesOf(bases), (std::set<int32_t>{ 6, 10, 14 }));
    for (const auto& [x, z] : bases)
        EXPECT_EQ(z, kGroundZ) << "the support on x " << x << " stands on the ground";
}

// What the animals see matches what is painted: a footing tile holds a support, the tiles between are open.
TEST_F(ZooFootings, MapViewMarksOnlyFootingTiles)
{
    build(true, true, true);
    const EnclosureMapView view;
    for (int32_t x = kPenFrom.x; x <= kPenTo.x; x++)
    {
        const bool footing = x == 10;
        const auto contents = view.contents({ x, kTrackY });
        EXPECT_EQ(contents.hasFooting, footing) << "x " << x;
        EXPECT_FALSE(contents.hasTrack) << "x " << x;
    }
}

// Upstream: the same run with no zoo paints every support upstream paints.
TEST_F(ZooFootings, UpstreamParkPaintsEverySupport)
{
    build(false, true, false);
    const auto bases = paintRun();
    EXPECT_EQ(tilesOf(bases), upstreamSupports());
    for (const auto& [x, z] : bases)
        EXPECT_EQ(z, kGroundZ) << "x " << x;
}

// A zoo park thins supports only over a pen that holds animals; a fenced but empty field keeps every support.
TEST_F(ZooFootings, ZooParkOutsideAPenPaintsEverySupport)
{
    build(true, true, false);
    EXPECT_EQ(tilesOf(paintRun()), upstreamSupports());
}

// M19 (D-2908): a trough that already stands on a footing is found, listed once, and never moved.
TEST_F(ZooFootings, PostLoadFindsTroughOnFooting)
{
    buildWithTroughs({ { 10, kTrackY }, { 11, kTrackY }, { 9, 9 } });
    const auto found = FindServiceObjectsOnFootings(gameState(), EnclosureMapView{}, PenEvidenceOf(gameState()));
    EXPECT_EQ(found, std::vector<TileCoordsXY>({ { 10, kTrackY } })) << "the footing; a tile beside it and one off the run are fine";
}

TEST_F(ZooFootings, PostLoadLeavesTroughInPlace)
{
    buildWithTroughs({ { 10, kTrackY } });
    tick(1);
    ExpectReloadMatchesUnbroken(*context, 500);
    EXPECT_EQ(troughsOn({ 10, kTrackY }), 1u) << "the save loaded with its trough where it was";
    EXPECT_EQ(FindServiceObjectsOnFootings(gameState(), EnclosureMapView{}, PenEvidenceOf(gameState())).size(), 1u);
}
