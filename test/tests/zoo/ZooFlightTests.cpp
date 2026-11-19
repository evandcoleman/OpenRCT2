/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M21a: a macaw flies. A scripted aviary with two perches and a footpath through it, the bird's flights recorded per
// tick and checked against absolute facts (it lands exactly on a perch's top, never stands on the footpath, stays under
// the net) and the permanent motion invariants. Losing the aviary mid-flight or on a perch brings the bird down first.

#include "AnimalMotionInvariants.h"
#include "ZooExhibitFixture.h"

#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/BarrierSecurity.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/FlightPath.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/welfare/Habitat.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kGroundZ = 14 * kCoordsZStep;
    constexpr uint32_t kRoamTicks = 6000;

    TileCoordsXY TileOf(const AnimalMotionSample& s)
    {
        return TileCoordsXY{ CoordsXY{ s.position.x, s.position.y } };
    }
} // namespace

class ZooMacawFlight : public ZooExhibitFixture
{
protected:
    ObjectEntryIndex macaw = kObjectEntryIndexNull;
    EntityId animalId = EntityId::GetNull();
    EnclosureId home = EnclosureId::GetNull();

    void housed(const TileCoordsXY& start)
    {
        macaw = loadSpeciesObject(kMacawId);
        ASSERT_NE(macaw, kObjectEntryIndexNull);
        home = encloseAround(start);
        ASSERT_FALSE(home.IsNull());
        auto* animal = spawnAnimal(start, home, macaw);
        ASSERT_NE(animal, nullptr);
        animalId = animal->id;
        tick(1);
    }

    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }

    const AnimalSpecies& species()
    {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(macaw)->getSpecies();
    }

    MotionBounds bounds()
    {
        return { 2 * species().gaits.maxStepPerTick() + 2, kMaxFlightZStep };
    }

    std::vector<Perch> perches()
    {
        const auto* habitat = GetZooState(gameState()).findHabitat(home);
        return habitat == nullptr ? std::vector<Perch>{} : habitat->perches;
    }

    void keepFed()
    {
        animal().fullness = Animal::kMaxNeed;
        animal().thirst = Animal::kMaxNeed;
    }

    AnimalMotionTrace record(uint32_t ticks)
    {
        AnimalMotionTrace trace{ SampleOf(0, animal()) };
        for (uint32_t i = 1; i <= ticks; i++)
        {
            keepFed();
            tick(1);
            trace.push_back(SampleOf(i, animal()));
        }
        return trace;
    }
};

TEST_F(ZooMacawFlight, TheScanFindsBothPerchesAtTheirTops)
{
    buildAviary(true);
    housed({ 4, 5 });
    const auto found = perches();
    ASSERT_EQ(found.size(), 2u);
    EXPECT_EQ(found[0].tile, kBranchTile);
    EXPECT_EQ(found[1].tile, kPostTile);
    EXPECT_GT(found[0].z, kGroundZ);
    EXPECT_GT(found[1].z, found[0].z) << "the post is taller than the branch";
}

TEST_F(ZooMacawFlight, FliesPerchToPerchWithoutATeleportAndLandsOnTheirTops)
{
    buildAviary(true);
    housed({ 4, 5 });
    const auto trace = record(kRoamTicks);

    EXPECT_EQ(FirstOf(MotionViolations(trace, bounds())), "") << "no teleports";
    const auto flying = std::count_if(trace.begin(), trace.end(), [](const auto& s) { return s.state == AnimalState::flying; });
    EXPECT_GT(flying, 100) << "it flies";

    const auto tops = perches();
    std::set<int32_t> topsOnTiles;
    for (const auto& s : trace)
    {
        EXPECT_LE(s.position.z, kGroundZ + kAviaryCeilingRise) << "under the net at tick " << s.tick;
        if (s.state == AnimalState::flying)
            continue;
        const auto tile = TileOf(s);
        const auto perch = std::find_if(tops.begin(), tops.end(), [&](const Perch& p) { return p.tile == tile; });
        if (perch != tops.end() && s.position.z != kGroundZ)
        {
            EXPECT_EQ(s.position.z, perch->z) << "perched exactly on the top at tick " << s.tick;
            topsOnTiles.insert(perch->z);
        }
    }
    EXPECT_EQ(topsOnTiles.size(), 2u) << "it perched on both over the run";
}

TEST_F(ZooMacawFlight, NeverStandsOnTheGuestFootpathThroughTheAviary)
{
    buildAviary(true);
    housed({ 4, 5 });
    const auto trace = record(kRoamTicks);
    const std::set<std::pair<int32_t, int32_t>> footpath{ { 6, 4 }, { 6, 5 }, { 6, 6 } };
    for (const auto& s : trace)
    {
        if (s.state == AnimalState::flying)
            continue;
        const auto tile = TileOf(s);
        EXPECT_EQ(footpath.count({ tile.x, tile.y }), 0u) << "on the footpath at tick " << s.tick;
    }
}

TEST_F(ZooMacawFlight, AnAviaryWithNoPerchesStillFliesFloorToFloor)
{
    buildAviary(false);
    housed({ 4, 5 });
    const auto trace = record(kRoamTicks);
    EXPECT_EQ(FirstOf(MotionViolations(trace, bounds())), "");
    for (const auto& s : trace)
        EXPECT_EQ(s.position.z == kGroundZ || s.state == AnimalState::flying, true) << "tick " << s.tick;
    EXPECT_GT(std::count_if(trace.begin(), trace.end(), [](const auto& s) { return s.state == AnimalState::flying; }), 100);
}

TEST_F(ZooMacawFlight, ABirdKeptByAFenceInsteadOfNetEscapesButOnlyAfterComingDown)
{
    buildAviary(true);
    housed(kPostTile);
    // Perched on the tall post, then a net panel is swapped for a fence: the ring is a pen, so it no longer holds it.
    auto& bird = animal();
    const auto perchTop = perches().back().z;
    bird.moveTo({ centreOf(kPostTile), perchTop });
    bird.state = AnimalState::idle;
    bird.stateTimer = 60000;
    ASSERT_TRUE(ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                    .removeFence({ 4, 6 }, 0)
                    .fence({ 4, 6 }, 0, kSteelFenceId)
                    .finish()
                    .success);
    AnimalMotionTrace trace{ SampleOf(0, animal()) };
    for (uint32_t i = 1; i <= 400; i++)
    {
        keepFed();
        tick(1);
        trace.push_back(SampleOf(i, animal()));
    }
    EXPECT_EQ(animal().state, AnimalState::unhoused);
    EXPECT_EQ(animal().getLocation().z, kGroundZ) << "it is loose on the ground";
    EXPECT_EQ(FirstOf(MotionViolations(trace, bounds())), "") << "it flew down, it did not drop";
    EXPECT_TRUE(std::any_of(trace.begin(), trace.end(), [](const auto& s) { return s.state == AnimalState::flying; }));
}

TEST_F(ZooMacawFlight, LosingTheNetWhileFlyingToAPerchComesDownFromThePerchWithoutADrop)
{
    buildAviary(true);
    housed({ 5, 5 });
    // Wait for a flight to a perch top (a roam picks a perch three times in four), well before it lands.
    bool aimedAtAPerch = false;
    for (uint32_t i = 0; i < kRoamTicks && !aimedAtAPerch; i++)
    {
        keepFed();
        tick(1);
        const auto& bird = animal();
        aimedAtAPerch = bird.state == AnimalState::flying && bird.flightTo.z > kGroundZ + kCoordsZStep
            && bird.flightStep + 4 < bird.flightSteps;
    }
    ASSERT_TRUE(aimedAtAPerch) << "no flight to a perch in " << kRoamTicks << " ticks";
    ASSERT_TRUE(ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                    .removeFence({ 4, 6 }, 0)
                    .fence({ 4, 6 }, 0, kSteelFenceId)
                    .finish()
                    .success);
    AnimalMotionTrace trace{ SampleOf(0, animal()) };
    for (uint32_t i = 1; i <= 800; i++)
    {
        keepFed();
        tick(1);
        trace.push_back(SampleOf(i, animal()));
    }
    EXPECT_EQ(animal().state, AnimalState::unhoused);
    EXPECT_EQ(animal().getLocation().z, kGroundZ) << "it is loose on the ground";
    EXPECT_EQ(FirstOf(MotionViolations(trace, bounds())), "") << "it flew down from the perch, it did not drop";
    EXPECT_TRUE(std::any_of(trace.begin(), trace.end(), [](const auto& s) { return s.state == AnimalState::flying; }));
}

TEST_F(ZooMacawFlight, ATakenAwayNetPanelLetsTheBirdOutButTheNetDoorNeverDoes)
{
    buildAviary(true);
    housed({ 5, 5 });
    // The door on the path side is a wall of its own: closed, the bird is kept for as long as it likes.
    const auto closed = record(2000);
    EXPECT_NE(closed.back().state, AnimalState::unhoused);
    EXPECT_TRUE(animal().isHoused()) << "a net door is never a gap";

    ASSERT_TRUE(ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                    .removeFence({ 9, 6 }, 2)
                    .finish()
                    .success);
    // A bird in the air finishes its flight first (D-3109), so give it time to land.
    for (uint32_t i = 0; i < 400 && animal().isHoused(); i++)
    {
        keepFed();
        tick(1);
    }
    EXPECT_FALSE(animal().isHoused()) << "a panel missing from the net opens the aviary";
}

TEST(ZooFliersUnhoused, OnlyAFlierOutsideAnAviaryLosesItsHome)
{
    std::vector<Enclosure> made;
    for (const auto kind : { ExhibitKind::aviary, ExhibitKind::pen, ExhibitKind::water })
    {
        Enclosure enclosure;
        enclosure.id = EnclosureId::FromUnderlying(static_cast<uint16_t>(made.size() + 1));
        enclosure.kind = kind;
        made.push_back(std::move(enclosure));
    }
    const std::vector<EnclosureId> homes{ made[0].id, made[1].id, made[2].id };
    const EnclosureRegistry registry(std::move(made), 4);
    const std::vector<EnclosureId> assignment{ homes[0], homes[1], homes[2], homes[1], EnclosureId::GetNull() };
    const std::vector<uint8_t> fliers{ 1, 1, 1, 0, 1 };
    const auto kept = UnhouseFliersOutsideAviaries(registry, assignment, fliers);
    EXPECT_EQ(kept[0], homes[0]) << "a flier in an aviary stays";
    EXPECT_TRUE(kept[1].IsNull()) << "a flier in a pen escapes";
    EXPECT_TRUE(kept[2].IsNull()) << "and in a water exhibit";
    EXPECT_EQ(kept[3], homes[1]) << "a walker in a pen stays";
    EXPECT_TRUE(kept[4].IsNull());
}
