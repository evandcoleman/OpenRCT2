/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FakeEnclosureMapView.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/object/Object.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/WallSceneryEntry.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <openrct2/zoo/enclosure/ExhibitKind.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr TileCoordsXY kLo{ 3, 3 };
    constexpr TileCoordsXY kHi{ 6, 5 };

    FakeEnclosureMapView RingOf(BarrierClass barrierClass)
    {
        FakeEnclosureMapView view(12, 12);
        view.fenceRect(kLo, kHi, 1, barrierClass);
        return view;
    }

    ExhibitKind KindOf(const FakeEnclosureMapView& view, const DetectorOptions& options = {})
    {
        const auto result = DetectRegion(view, { 4, 4 }, options);
        EXPECT_TRUE(result.enclosed);
        return result.kind;
    }
} // namespace

TEST(ZooExhibitKind, AFenceRingIsAPen)
{
    EXPECT_EQ(KindOf(RingOf(BarrierClass::fence)), ExhibitKind::pen);
}

TEST(ZooExhibitKind, ARingWithAGlassPaneIsAWaterExhibit)
{
    auto view = RingOf(BarrierClass::fence);
    view.clearWalls({ 4, 5 }).wall({ 4, 5 }, kNorth, 0, 1, false, BarrierClass::glass);
    view.wall({ 4, 5 }, kEast, 0, 1, false, BarrierClass::fence);
    EXPECT_EQ(KindOf(view), ExhibitKind::water);
}

TEST(ZooExhibitKind, ARingOfNetIsAnAviary)
{
    EXPECT_EQ(KindOf(RingOf(BarrierClass::net)), ExhibitKind::aviary);
}

TEST(ZooExhibitKind, NetMixedWithFenceIsAPen)
{
    auto view = RingOf(BarrierClass::net);
    view.clearWalls({ 5, 3 }).wall({ 5, 3 }, kSouth, 0, 1, false, BarrierClass::fence);
    EXPECT_EQ(KindOf(view), ExhibitKind::pen);
}

TEST(ZooExhibitKind, NetMixedWithGlassIsAPen)
{
    auto view = RingOf(BarrierClass::net);
    view.clearWalls({ 5, 3 }).wall({ 5, 3 }, kSouth, 0, 1, false, BarrierClass::glass);
    EXPECT_EQ(KindOf(view), ExhibitKind::pen);
}

TEST(ZooExhibitKind, ANetDoorTakesTheNetsClass)
{
    auto view = RingOf(BarrierClass::net);
    view.gate({ 5, 3 }, kSouth, 3);
    // gate() builds a fence-class door; a net door replaces it.
    view.clearWalls({ 5, 3 }).wall({ 5, 3 }, kSouth, 0, 3, true, BarrierClass::net);
    EXPECT_EQ(KindOf(view), ExhibitKind::aviary);
}

TEST(ZooExhibitKind, AFenceDoorInANetRingMakesAPen)
{
    auto view = RingOf(BarrierClass::net);
    view.gate({ 5, 3 }, kSouth, 3);
    EXPECT_EQ(KindOf(view), ExhibitKind::pen);
}

TEST(ZooExhibitKind, AWallInsideTheRegionDoesNotChangeItsKind)
{
    auto view = RingOf(BarrierClass::net);
    // A glass divider across the middle splits nothing off: it has a gap, and it is no boundary edge.
    view.wall({ 4, 4 }, kNorth, 0, 1, false, BarrierClass::glass);
    EXPECT_EQ(KindOf(view), ExhibitKind::aviary);
}

TEST(ZooExhibitKind, ANetOnAnEdgeBeatsAFenceStackedOnTheSameEdge)
{
    auto view = RingOf(BarrierClass::net);
    // A low fence under the net panel on one edge: that edge is still net.
    view.wall({ 5, 3 }, kSouth, 0, 1, false, BarrierClass::fence);
    EXPECT_EQ(KindOf(view), ExhibitKind::aviary);
}

TEST(ZooExhibitKind, NamesRoundTripAndUnknownIsRejected)
{
    for (const auto kind : { ExhibitKind::pen, ExhibitKind::water, ExhibitKind::aviary })
        EXPECT_EQ(ExhibitKindFromName(ExhibitKindName(kind)), kind);
    EXPECT_FALSE(ExhibitKindFromName("aquarium").has_value());
    EXPECT_FALSE(ExhibitKindFromName("").has_value());
}

TEST(ZooExhibitKind, AFootpathInAFenceRingStaysPathInsideEvenWhenGuestPathsAreAllowed)
{
    auto view = RingOf(BarrierClass::fence);
    view.path({ 4, 4 });
    const DetectorOptions options{ .allowGuestPaths = true };
    const auto result = DetectRegion(view, { 5, 4 }, options);
    EXPECT_FALSE(result.enclosed);
    EXPECT_EQ(result.reason, RegionReason::pathInside);
}

TEST(ZooExhibitKind, AFootpathInAnAviaryIsInsideItAndListed)
{
    auto view = RingOf(BarrierClass::net);
    view.path({ 4, 4 }).path({ 5, 4 });
    const DetectorOptions options{ .allowGuestPaths = true };
    const auto result = DetectRegion(view, { 6, 4 }, options);
    ASSERT_TRUE(result.enclosed);
    EXPECT_EQ(result.kind, ExhibitKind::aviary);
    const std::vector<TileCoordsXYZ> expected{ { 4, 4, kFakeGroundZ / kCoordsZStep }, { 5, 4, kFakeGroundZ / kCoordsZStep } };
    EXPECT_EQ(result.interiorPaths, expected);
}

TEST(ZooExhibitKind, WithoutAllowGuestPathsAnAviaryPathIsStillPathInside)
{
    auto view = RingOf(BarrierClass::net);
    view.path({ 4, 4 });
    const DetectorOptions options{ .allowGuestPaths = false };
    EXPECT_EQ(DetectRegion(view, { 6, 4 }, options).reason, RegionReason::pathInside);
}

TEST(ZooExhibitKind, ADoorRingOfNetOpensToGuestsButHoldsAnimals)
{
    auto view = RingOf(BarrierClass::net);
    view.clearWalls({ 5, 3 }).wall({ 5, 3 }, kSouth, 0, 1, true, BarrierClass::net);
    view.path({ 5, 2 });
    const DetectorOptions options{ .allowGuestPaths = true };
    const auto result = DetectRegion(view, { 4, 4 }, options);
    ASSERT_TRUE(result.enclosed);
    EXPECT_EQ(result.kind, ExhibitKind::aviary);
    EXPECT_EQ(result.gates.size(), 1u);
}

// The wall object says what it is made of (`properties.zooBarrier`, D-3101).
class ZooWallBarrierClass : public ZooTestFixture
{
protected:
    template<typename Mutate>
    static std::unique_ptr<Object> LoadMutated(std::string_view id, const std::string& name, Mutate mutate)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(id));
        mutate(root["properties"]);
        const auto dir = std::filesystem::temp_directory_path() / ("zoo-wall-class-" + name);
        std::filesystem::create_directories(dir);
        const auto path = (dir / "object.json").string();
        Json::WriteToFile(path, root);
        auto object = ObjectFactory::CreateObjectFromJsonFile(path, false);
        std::filesystem::remove_all(dir);
        return object;
    }

    static BarrierClass ClassOf(const std::unique_ptr<Object>& object)
    {
        return static_cast<const WallSceneryEntry*>(object->GetLegacyData())->zooBarrier;
    }
};

TEST_F(ZooWallBarrierClass, AWallWithoutTheFieldIsAFence)
{
    const auto wall = LoadMutated("zoo.wall.fence_wood", "plain", [](json_t& p) { p.erase("zooBarrier"); });
    ASSERT_NE(wall, nullptr);
    EXPECT_EQ(ClassOf(wall), BarrierClass::fence);
}

TEST_F(ZooWallBarrierClass, GlassAndNetAreRead)
{
    const auto glass = LoadMutated("zoo.wall.fence_wood", "glass", [](json_t& p) { p["zooBarrier"] = "glass"; });
    ASSERT_NE(glass, nullptr);
    EXPECT_EQ(ClassOf(glass), BarrierClass::glass);
    const auto net = LoadMutated("zoo.wall.fence_wood", "net", [](json_t& p) { p["zooBarrier"] = "net"; });
    ASSERT_NE(net, nullptr);
    EXPECT_EQ(ClassOf(net), BarrierClass::net);
}

TEST_F(ZooWallBarrierClass, AnUnknownClassFailsTheLoad)
{
    EXPECT_EQ(LoadMutated("zoo.wall.fence_wood", "junk", [](json_t& p) { p["zooBarrier"] = "wire"; }), nullptr);
    EXPECT_EQ(LoadMutated("zoo.wall.fence_wood", "number", [](json_t& p) { p["zooBarrier"] = 2; }), nullptr);
}
