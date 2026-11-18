/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M13 step 5 (D-2302): the pen gate's door swing is a pure function of how near a crossing actor is, so it opens
// and shuts continuously and needs no state. The trace test runs the real keeper visit of D-1409.

#include "ZooTestFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/paint/tile_element/Paint.Wall.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/WallElement.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/presentation/GateDoor.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::GateDoor;
using namespace OpenRCT2::ZooTest;

TEST(ZooGateDoor, FramesMonotonicWithDistance)
{
    uint8_t previous = kOpen;
    for (double distance = 0.0; distance <= 24.0; distance += 0.25)
    {
        const auto level = LevelAt(distance);
        EXPECT_LE(level, previous) << "farther must never open more, at " << distance;
        EXPECT_GE(previous - level, 0);
        EXPECT_LE(previous - level, 1) << "one swing step at a time, at " << distance;
        previous = level;
    }
    EXPECT_EQ(LevelAt(0.0), kOpen);
    EXPECT_EQ(LevelAt(kOpenWithin), kOpen);
    EXPECT_EQ(LevelAt(kClosedAtDistance), kShut);
    EXPECT_EQ(LevelAt(1000.0), kShut);
}

// The backwards bit of a door wall's animation frame (Paint.Wall.cpp): it picks the other half of the door table.
constexpr uint8_t kBackwardsBit = 1 << 4;

// M14 (D-2417): a swinging pen gate is painted from the backwards half of the door table, which swings the leaf into
// the wall's own tile; that tile's ground is painted before the wall. The forwards half swings it into the neighbouring
// tile, and at the camera-facing edges that tile is painted after the wall, so its ground covered the leaf: the m14
// gate capture showed only the posts and lintel at 45 and 90 degrees.
TEST(ZooGateDoor, LevelsMapToTheInwardSwingFrames)
{
    EXPECT_EQ(AnimationFrame(kShut), 0);
    EXPECT_EQ(AnimationFrame(1), 2 | kBackwardsBit);
    EXPECT_EQ(AnimationFrame(2), 3 | kBackwardsBit);
    EXPECT_EQ(AnimationFrame(3), 4 | kBackwardsBit);
    EXPECT_EQ(AnimationFrame(kOpen), 5 | kBackwardsBit);
}

namespace
{
    uint8_t sAskedDirection = 0xFF;

    std::optional<uint8_t> RecordingProvider(const CoordsXY&, uint8_t direction)
    {
        sAskedDirection = direction;
        return uint8_t{ 4 };
    }

    // Puts the zoo's own provider back however the test ends (ZooModule installs it at start-up).
    struct ProviderGuard
    {
        explicit ProviderGuard(WallDoorFrameProvider provider)
        {
            SetWallDoorFrameProvider(provider);
        }
        ~ProviderGuard()
        {
            SetWallDoorFrameProvider(PaintFrame);
        }
    };
} // namespace

// M14 (D-2417): the provider is asked about the wall's own edge. Painting hands the wall's direction rotated by the
// camera, which at rotations 1-3 names another edge of the tile: the gate never swung there, and a door wall on the
// edge the rotation named could swing instead.
TEST(ZooGateDoor, PaintSeamAsksAboutTheWallsOwnEdge)
{
    const ProviderGuard guard(RecordingProvider);
    for (uint8_t direction = 0; direction < 4; direction++)
    {
        WallElement wall{};
        wall.setDirection(direction);
        sAskedDirection = 0xFF;
        EXPECT_EQ(WallDoorAnimationFrame({ 32, 32 }, wall), 4);
        EXPECT_EQ(sAskedDirection, direction);
    }
}

TEST(ZooGateDoor, EdgeCentresSitOnTheWallsEdge)
{
    // Paint.Wall.cpp's door boxes: direction 0 on the tile's x = 0 edge, 1 on y = 32, 2 on x = 32, 3 on y = 0.
    const CoordsXY tile{ 64, 96 };
    EXPECT_EQ(EdgeCentre(tile, 0), (CoordsXY{ 64, 112 }));
    EXPECT_EQ(EdgeCentre(tile, 1), (CoordsXY{ 80, 128 }));
    EXPECT_EQ(EdgeCentre(tile, 2), (CoordsXY{ 96, 112 }));
    EXPECT_EQ(EdgeCentre(tile, 3), (CoordsXY{ 80, 96 }));
}

TEST(ZooGateDoor, NearestActorDecides)
{
    const CoordsXY tile{ 0, 0 };
    const auto centre = EdgeCentre(tile, 2);
    const std::vector<CoordsXY> far{ { centre.x + 40, centre.y }, { centre.x, centre.y - 30 } };
    EXPECT_EQ(LevelFor(tile, 2, far), kShut);
    auto both = far;
    both.push_back({ centre.x - 2, centre.y });
    EXPECT_EQ(LevelFor(tile, 2, both), kOpen);
    EXPECT_EQ(LevelFor(tile, 2, {}), kShut);
}

// The m5 pen (11-15 x 14-18), gate between (15, 16) inside and (16, 16) on the path: wall tile (15, 16) direction 2.
class ZooGateDoorVisit : public ZooTestFixture
{
protected:
    static constexpr uint32_t kVisitTicks = 6000;
    static constexpr CoordsXY kGateTile{ 15 * 32, 16 * 32 };
    static constexpr uint8_t kGateDirection = 2;

    void SetUp() override
    {
        ZooTestFixture::SetUp();
        const auto* scenario = FindScriptedScenario("m5-capybara");
        ASSERT_NE(scenario, nullptr);
        seed();
        const auto built = scenario->build(gameState(), *context, scenario->defaults);
        ASSERT_TRUE(built.success) << built.error;
        tick(1);
    }

    static Staff* Keeper()
    {
        for (auto* staff : EntityList<Staff>())
            if (staff->assignedStaffType == StaffType::zookeeper)
                return staff;
        return nullptr;
    }

    static uint8_t Level()
    {
        return LevelFor(kGateTile, kGateDirection, CrossingActors());
    }
};

TEST_F(ZooGateDoorVisit, TraceOfKeeperVisit)
{
    // Three piles to clean, so the keeper goes in and comes out again.
    for (const TileCoordsXY tile : { TileCoordsXY{ 12, 15 }, TileCoordsXY{ 13, 17 }, TileCoordsXY{ 14, 14 } })
    {
        const auto centre = tile.toCoordsXY().toTileCentre();
        ASSERT_NE(Dung::create(gameState(), { centre, TileElementHeight(centre) }, 0, 0), nullptr);
    }
    auto* keeper = Keeper();
    ASSERT_NE(keeper, nullptr);

    uint8_t previous = Level();
    uint8_t peak = 0;
    uint32_t ticksOpen = 0;
    bool visited = false;
    std::string violation;
    for (uint32_t t = 0; t < kVisitTicks; t++)
    {
        tick(1);
        const auto level = Level();
        const int32_t change = std::abs(static_cast<int32_t>(level) - previous);
        if (change > 1 && violation.empty())
            violation = "door jumped " + std::to_string(change) + " levels at tick " + std::to_string(t);
        peak = std::max(peak, level);
        ticksOpen += level == kOpen ? 1 : 0;
        visited = visited || keeper->state == PeepState::tendingEnclosure;
        previous = level;
        if (visited && keeper->state != PeepState::tendingEnclosure)
            break;
    }

    EXPECT_TRUE(violation.empty()) << violation;
    EXPECT_TRUE(visited);
    EXPECT_EQ(peak, kOpen) << "the door opens for the crossing";
    EXPECT_GE(ticksOpen, 1u);
    EXPECT_EQ(Level(), kShut) << "back on the path the door has shut again";
}

TEST_F(ZooGateDoorVisit, LedAnimalOpensGate)
{
    ASSERT_EQ(Level(), kShut);
    Animal* animal = nullptr;
    for (auto* candidate : EntityList<Animal>())
        animal = candidate;
    ASSERT_NE(animal, nullptr);

    const auto centre = EdgeCentre(kGateTile, kGateDirection);
    animal->x = centre.x - 2;
    animal->y = centre.y;
    animal->state = AnimalState::roaming;
    EXPECT_EQ(Level(), kShut) << "a pen animal in the doorway does not open it";
    animal->state = AnimalState::led;
    EXPECT_EQ(Level(), kOpen);
    animal->x = centre.x - 20;
    EXPECT_EQ(Level(), kShut);
}

// M13 review P1 (D-2321): the paint seam answers only for a pen gate the zoo knows about, and only while someone is
// crossing it. Every other door wall keeps the frame and backwards bit saved on its element.
class ZooGateDoorPaintSeam : public ZooGateDoorVisit
{
protected:
    // The path tile outside the gate, and the edge of it that faces the pen (the same physical edge as the wall's).
    static constexpr CoordsXY kPathTile{ 16 * 32, 16 * 32 };
    static constexpr uint8_t kPathEdge = 0;

    static Animal* LeadAnimalTo(const CoordsXY& position)
    {
        Animal* animal = nullptr;
        for (auto* candidate : EntityList<Animal>())
            animal = candidate;
        if (animal != nullptr)
        {
            animal->x = position.x;
            animal->y = position.y;
            animal->state = AnimalState::led;
        }
        return animal;
    }
};

TEST_F(ZooGateDoorPaintSeam, ShutPenGateKeepsItsSavedFrame)
{
    ASSERT_TRUE(CrossingActors().empty());
    EXPECT_FALSE(PaintFrame(kGateTile, kGateDirection).has_value());
    EXPECT_FALSE(PaintFrame(kPathTile, kPathEdge).has_value());
}

TEST_F(ZooGateDoorPaintSeam, NonGateDoorKeepsItsSavedFrame)
{
    // A door wall nowhere near a gate, with no actor about, and with a led animal standing in its doorway.
    const CoordsXY tile{ 12 * 32, 14 * 32 };
    EXPECT_FALSE(PaintFrame(tile, 3).has_value());
    ASSERT_NE(LeadAnimalTo(EdgeCentre(tile, 3)), nullptr);
    EXPECT_FALSE(PaintFrame(tile, 3).has_value()) << "a vehicle-style door (frames 1-6) is never repainted";
}

TEST_F(ZooGateDoorPaintSeam, NeighbouringEdgeOfTheGateTileIsNotTheGate)
{
    ASSERT_NE(LeadAnimalTo(EdgeCentre(kGateTile, kGateDirection)), nullptr);
    EXPECT_TRUE(PaintFrame(kGateTile, kGateDirection).has_value());
    EXPECT_FALSE(PaintFrame(kGateTile, 1).has_value()) << "another wall on the same tile, a different edge";
}

TEST_F(ZooGateDoorPaintSeam, PenGateSwingsForACrossingActor)
{
    ASSERT_NE(LeadAnimalTo(EdgeCentre(kGateTile, kGateDirection)), nullptr);
    EXPECT_EQ(PaintFrame(kGateTile, kGateDirection), AnimationFrame(kOpen));
    EXPECT_EQ(PaintFrame(kPathTile, kPathEdge), AnimationFrame(kOpen)) << "the wall on the path tile's side of the edge";
}
