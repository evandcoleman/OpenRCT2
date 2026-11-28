/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M26 B4 (D-3739, game-presentation rules): a swimmer behind a water moat is not held (B3), and the escape it makes is
// recorded per tick. The permanent invariants (AnimalMotionInvariants.h) were written first and watched to fail on a
// scripted bad trace before the escape rule changed.

#include "AnimalMotionInvariants.h"
#include "ZooExhibitFixture.h"

#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kLevelZ = 14 * kCoordsZStep; // flatLand(14): the ground, and the surface of the dug moat
    constexpr int32_t kMoatRow = 3;                // the moat runs along y = 3, x = 4..9, in front of the pen's south edge
    constexpr TileCoordsXY kFarBank{ 6, 2 };
    constexpr uint32_t kCrossingTicks = 3000;

    AnimalMotionSample Sample(uint32_t tick, CoordsXYZ position, bool visible, AnimalAnimation anim)
    {
        return { tick, position, visible, AnimalState::unhoused, anim, 0 };
    }

    bool InMoat(const AnimalMotionSample& s)
    {
        const TileCoordsXY tile{ CoordsXY{ s.position.x, s.position.y } };
        return tile.y == kMoatRow && tile.x >= 4 && tile.x <= 9;
    }
} // namespace

// The invariants must fail where they should before they are trusted on a real trace.
TEST(ZooMoatInvariants, ABadCrossingBreaksEveryCheck)
{
    const MotionBounds bounds{ 2, kMaxZStepPerTick };
    const auto surface = [](const AnimalMotionSample&) { return kLevelZ; };
    const auto at = [](uint32_t tick, int32_t y) { return Sample(tick, { 208, y, kLevelZ }, true, AnimalAnimation::walk); };
    AnimalMotionTrace clean{ at(0, 140), at(1, 139), at(2, 138) };
    EXPECT_TRUE(MotionViolations(clean, bounds).empty());
    EXPECT_TRUE(WaterSurfaceViolations(clean, surface).empty());

    auto teleported = clean;
    teleported[2].position.y = 70; // across the moat in one tick
    EXPECT_EQ(MotionViolations(teleported, bounds).size(), 1u) << "a 68-unit step";

    auto flickered = clean;
    flickered[1].visible = false;
    EXPECT_EQ(MotionViolations(flickered, bounds).size(), 1u) << "hidden for a tick";

    auto sunk = clean;
    sunk[1].position.z = kLevelZ - 2 * kCoordsZStep; // on the bed of the moat, under the surface
    EXPECT_EQ(WaterSurfaceViolations(sunk, surface).size(), 1u) << "standing on the bed";
    auto floating = clean;
    floating[2].position.z = kLevelZ + kCoordsZStep;
    EXPECT_EQ(WaterSurfaceViolations(floating, surface).size(), 1u) << "above the surface";
}

class ZooMoatScenario : public ZooExhibitFixture
{
protected:
    ObjectEntryIndex otter = kObjectEntryIndexNull;
    EntityId animalId = EntityId::GetNull();

    // A steel pen (tiles 4..9 x 4..8) whose south side has no fence: a two-step pool along y = 3 stands in front of it, and
    // a footpath runs along the far bank at y = 2.
    void SetUp() override
    {
        ZooExhibitFixture::SetUp();
        Zoo::ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll().pathLine({ 3, 2 }, { 10, 2 });
        for (int32_t x = kExhibitMin.x; x <= kExhibitMax.x; x++)
            builder.pool({ x, kMoatRow }, 2);
        builder.fenceRect(kExhibitMin, kExhibitMax, kSteelFenceId);
        for (int32_t x = kExhibitMin.x; x <= kExhibitMax.x; x++)
            builder.removeFence({ x, kExhibitMin.y }, kPathSide);
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
        otter = loadSpeciesObject(kOtterId);
        ASSERT_NE(otter, kObjectEntryIndexNull);
    }

    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }

    const AnimalSpecies& species()
    {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(otter)->getSpecies();
    }

    void houseTheOtter()
    {
        const TileCoordsXY start{ 6, 6 };
        const auto pen = encloseAround(start);
        ASSERT_FALSE(pen.IsNull()) << "walls and the moat close the pen";
        auto* spawned = spawnAnimal(start, pen, otter);
        ASSERT_NE(spawned, nullptr);
        animalId = spawned->id;
        GetZooState(gameState()).enclosuresDirty = true;
        tick(1);
    }
};

TEST_F(ZooMoatScenario, ASwimmerCrossesAWaterMoatWithoutTeleporting)
{
    houseTheOtter();
    ASSERT_FALSE(animal().isHoused()) << "the water moat does not hold a swimmer";

    // Script the escape: it heads for the far bank across the moat, fed and watered so nothing interrupts it.
    auto& a = animal();
    a.state = AnimalState::unhoused;
    a.subState = 1;
    a.destination = centreOf(kFarBank);
    AnimalMotionTrace trace{ SampleOf(0, a) };
    for (uint32_t i = 1; i <= kCrossingTicks; i++)
    {
        animal().fullness = Animal::kMaxNeed;
        animal().thirst = Animal::kMaxNeed;
        tick(1);
        trace.push_back(SampleOf(i, animal()));
        const TileCoordsXY here{ CoordsXY{ animal().x, animal().y } };
        if (here.y <= kFarBank.y)
            break;
    }

    const auto reached = trace.back();
    EXPECT_LE(TileCoordsXY(CoordsXY{ reached.position.x, reached.position.y }).y, kFarBank.y) << "it reached the far bank";
    const auto fastest = 2 * species().gaits.maxStepPerTick(); // both axes, for the bound on |dx| + |dy|
    EXPECT_EQ(FirstOf(MotionViolations(trace, { fastest })), "") << "no teleports, no flicker";
    EXPECT_EQ(FirstOf(MediumViolations(trace, InMoat)), "") << "swim exactly where the moat is deep";
    EXPECT_EQ(FirstOf(WaterSurfaceViolations(trace, [](const AnimalMotionSample&) { return kLevelZ; })), "")
        << "z follows the water surface";
    const auto swimming = std::count_if(trace.begin(), trace.end(), [](const auto& s) { return s.anim == AnimalAnimation::swim; });
    EXPECT_GT(swimming, 0) << "it swam the moat";
}
