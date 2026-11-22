/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3650, D-3653: the water tests in ZooWaterWalkTests.cpp name their species. This sweeps every committed walker, from
// the object data, through the same scripted day in one shared pen with a deep pond and a shallow margin: a lap of the
// dry north row, a crossing straight through the pond, a forced drink, then free wandering. Every tick, from the map
// under the animal, never from the animal's own idea of where it is:
//   - it never stands where its water access refuses (WaterRefuses on the depth under it),
//   - it shows the in-water animation (the swim slot) exactly when it is on a flooded tile it may enter: a swimmer swims,
//     a wader shows its wade pose (D-3652), a dry walker never does,
//   - no teleports (AnimalMotionInvariants.h) and no flicker at the water's edge.

#include "AnimalMotionInvariants.h"
#include "WaterWalkTrace.h"
#include "ZooExhibitFixture.h"
#include "ZooSpeciesRoster.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/AnimalRoute.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <string>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // The pen's pool (tiles 5..8 x 5..7): a deep core on row 6, a shallow margin round it. A swimmer crosses it, a wader
    // may use the margin, a dry walker is stopped by its edge (a roaming animal walks straight at its target and idles
    // when blocked).
    constexpr uint8_t kDeepSteps = 2;
    constexpr uint8_t kShallowSteps = 1;
    constexpr TileCoordsXY kNearBank{ 4, 6 };
    constexpr TileCoordsXY kNorthWest{ 4, 4 };
    constexpr TileCoordsXY kNorthEast{ 9, 4 };
    constexpr TileCoordsXY kFarBank{ 9, 6 };
    constexpr int32_t kLongestLegTiles = 5;
    constexpr int32_t kMinTravelTiles = 4;
    // How close to the pool's footprint the scripted day must bring every species: a quarter tile. The first tile (4,6) is
    // already beside the pool, so a bound in tiles would be met before anything moved.
    constexpr int32_t kPoolEdgeUnits = 8;
    constexpr uint32_t kWanderTicks = 600;
    // A leg that has not arrived after this many times what the species' amble needs has failed to move.
    constexpr uint32_t kLegSlack = 2;

    // Ticks the species' amble needs for `tiles` (gaits are Q16 world units a tick; a tile is 32 units).
    uint32_t LegTicks(const AnimalSpecies& species, int32_t tiles)
    {
        const uint64_t perTick = std::max<uint32_t>(species.gaits.amble, 1);
        return static_cast<uint32_t>(kLegSlack * static_cast<uint64_t>(tiles) * 32 * kAnimalQ16One / perTick);
    }

    struct SoakResult
    {
        AnimalMotionTrace motion;
        WaterTrace water;
    };
} // namespace

class ZooWaterSoak : public ZooExhibitFixture
{
protected:
    ObjectEntryIndex speciesIndex = kObjectEntryIndexNull;
    EntityId animalId = EntityId::GetNull();
    SoakResult run;

    void buildPondPen()
    {
        Zoo::ScriptedParkBuilder builder(gameState(), *context);
        StartPark(builder);
        for (int32_t y = kPoolMin.y; y <= kPoolMax.y; y++)
            for (int32_t x = kPoolMin.x; x <= kPoolMax.x; x++)
                builder.pool({ x, y }, y == 6 && x > kPoolMin.x && x < kPoolMax.x ? kDeepSteps : kShallowSteps);
        builder.exhibitRect(kExhibitMin, kExhibitMax, kSteelFenceId, kGlassWallId, kPathSide);
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
    }

    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }

    const AnimalSpecies& species()
    {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(speciesIndex)->getSpecies();
    }

    void record(uint32_t tick)
    {
        run.motion.push_back(SampleOf(tick, animal()));
        run.water.push_back(WaterSampleOf(tick, animal()));
    }

    void keepFed()
    {
        animal().fullness = Animal::kMaxNeed;
        animal().thirst = Animal::kMaxNeed;
    }

    // Roams toward `tile`'s centre until the animal stops roaming (arrived, or blocked and paused) or the budget ends.
    void leg(const TileCoordsXY& tile)
    {
        auto& a = animal();
        a.state = AnimalState::roaming;
        a.subState = 0;
        a.stateTimer = 0;
        a.destination = centreOf(tile);
        a.frame = 0;
        const auto start = run.motion.back().tick;
        const auto budget = LegTicks(species(), kLongestLegTiles);
        for (uint32_t i = 1; i <= budget; i++)
        {
            keepFed();
            tick(1);
            record(start + i);
            if (animal().state != AnimalState::roaming)
                break;
        }
    }

    // Forces the need to drink and lets the animal go; records until it is drinking.
    void thirstyTrip()
    {
        animal().fullness = Animal::kMaxNeed;
        animal().thirst = 0;
        const auto start = run.motion.back().tick;
        for (uint32_t i = 1; i <= LegTicks(species(), kLongestLegTiles) && animal().state != AnimalState::drinking; i++)
        {
            animal().fullness = Animal::kMaxNeed;
            tick(1);
            record(start + i);
        }
    }

    // Free wandering: the animal picks its own destinations.
    void wander(uint32_t ticks)
    {
        const auto start = run.motion.back().tick;
        for (uint32_t i = 1; i <= ticks; i++)
        {
            keepFed();
            tick(1);
            record(start + i);
        }
    }

    // One species through the scripted day, in a fresh trace.
    void soak(const std::string& objectId)
    {
        run = {};
        speciesIndex = loadSpeciesObject(objectId);
        ASSERT_NE(speciesIndex, kObjectEntryIndexNull) << objectId;
        const auto pen = encloseAround(kNearBank);
        ASSERT_FALSE(pen.IsNull());
        auto* spawned = spawnAnimal(kNearBank, pen, speciesIndex);
        ASSERT_NE(spawned, nullptr);
        animalId = spawned->id;
        tick(1);
        record(0);
        // Along the dry north row to the far corner and down to the far bank, then straight back across the pond: a
        // swimmer swims it, a wader stops at the margin's edge, a dry walker at the pond's.
        leg(kNorthWest);
        leg(kNorthEast);
        leg(kFarBank);
        leg(kNearBank);
        thirstyTrip();
        wander(kWanderTicks);
    }

    // World units from `position` to the pool's footprint (0 over it): the larger of the two axis gaps.
    static int32_t DistanceToPool(const CoordsXYZ& position)
    {
        const auto gap = [](int32_t at, int32_t firstTile, int32_t lastTile) {
            return std::max({ firstTile * 32 - at, at - ((lastTile + 1) * 32 - 1), 0 });
        };
        return std::max(gap(position.x, kPoolMin.x, kPoolMax.x), gap(position.y, kPoolMin.y, kPoolMax.y));
    }

    void check(const std::string& objectId)
    {
        SCOPED_TRACE(objectId);
        const auto& motion = run.motion;
        const auto& water = run.water;
        const auto access = species().waterAccess();
        const auto footing = access == WaterAccess::swim ? Footing::any
            : access == WaterAccess::wade                ? Footing::shallow
                                                         : Footing::dry;
        const bool entersWater = access != WaterAccess::dry;
        const auto flooded = [](const AnimalMotionSample& s) {
            return WaterDepthAt(CoordsXY{ s.position.x, s.position.y }) > 0;
        };
        // The in-water pose is the swim slot, a swimmer's swim and a wader's wade (D-3652): "deep" here means "where the
        // pose belongs".
        const auto poseBelongs = [&](const AnimalMotionSample& s) { return entersWater && flooded(s); };

        EXPECT_EQ(FirstOf(WaterViolations(water, footing)), "") << "stood in water its access refuses";
        // The same rule through the game's own predicate, so a divergence between it and the test's footing shows too.
        const auto refused = std::find_if(water.begin(), water.end(), [&](const WaterSample& s) {
            return s.visible && WaterRefuses(access, s.depth);
        });
        EXPECT_EQ(refused, water.end()) << "WaterRefuses says it stood on water " << refused->depth << " deep at tick "
                                        << refused->tick;
        EXPECT_EQ(FirstOf(MediumViolations(motion, poseBelongs)), "") << "in-water frames exactly where it is in the water";
        EXPECT_EQ(FirstOf(MotionViolations(motion, { 2 * species().gaits.maxStepPerTick() })), "") << "no teleports";
        EXPECT_EQ(FirstOf(FlickerViolations(water)), "") << "hidden for up to a second and back";

        // Not vacuous: the scripted day went somewhere, and a swimmer used the water it is allowed.
        const auto from = motion.front().position;
        const auto farthest = std::max_element(motion.begin(), motion.end(), [&](const auto& a, const auto& b) {
            return StepBetween({ 0, from }, a) < StepBetween({ 0, from }, b);
        });
        EXPECT_GE(StepBetween({ 0, from }, *farthest), kMinTravelTiles * 32) << "the scripted day never went anywhere";
        // The north-row lap alone clears the bound above, so the pool itself must have been met: every species came
        // to its edge (a dry walker stops there, a wader and a swimmer go on), and one that may enter went in.
        const auto closest = std::min_element(motion.begin(), motion.end(), [](const auto& a, const auto& b) {
            return DistanceToPool(a.position) < DistanceToPool(b.position);
        });
        EXPECT_LE(DistanceToPool(closest->position), kPoolEdgeUnits) << "never came to the pool's edge";
        if (access != WaterAccess::dry)
        {
            EXPECT_GT(
                std::count_if(water.begin(), water.end(), [](const WaterSample& s) { return s.visible && s.depth > 0; }), 0)
                << "a species that may enter the water never did";
        }
    }
};

TEST_F(ZooWaterSoak, NoSpeciesStandsInWaterItRefuses)
{
    buildPondPen();
    const auto walkers = WalkerIdsFromData();
    ASSERT_FALSE(walkers.empty());
    for (const auto& id : walkers)
    {
        soak(id);
        ASSERT_FALSE(HasFatalFailure()) << id;
        check(id);
        animal().remove(gameState());
    }
}
