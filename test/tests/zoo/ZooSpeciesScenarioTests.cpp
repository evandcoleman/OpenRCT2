/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M5: every species has a scripted pen built for its habitat (harness/Scenarios.cpp).

#include "ZooTestFixture.h"

#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/object/AnimalObject.h>

#include <algorithm>
#include <map>
#include <ranges>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    struct SpeciesCase
    {
        std::string_view scenario;
        std::string_view species;
        size_t animals;
        std::string_view surface;
    };

    constexpr SpeciesCase kSpeciesCases[] = {
        { "m5-capybara", "zoo.animal.capybara", 3, "rct2.terrain_surface.grass" },
        { "m5-flamingo", "zoo.animal.flamingo", 3, "rct2.terrain_surface.sand" },
        { "m5-giant-tortoise", "zoo.animal.giant_tortoise", 2, "rct2.terrain_surface.grass" },
        { "m5-meerkat", "zoo.animal.meerkat", 4, "rct2.terrain_surface.sand" },
        { "m5-zebra", "zoo.animal.zebra", 3, "rct2.terrain_surface.grass" },
        { "m5-ring-tailed-lemur", "zoo.animal.ring_tailed_lemur", 4, "rct2.terrain_surface.grass" },
        { "m5-red-panda", "zoo.animal.red_panda", 2, "rct2.terrain_surface.grass" },
        { "m5-giraffe", "zoo.animal.giraffe", 3, "rct2.terrain_surface.grass" },
        { "m5-red-kangaroo", "zoo.animal.red_kangaroo", 3, "rct2.terrain_surface.grass" },
        { "m5-lion", "zoo.animal.lion", 2, "rct2.terrain_surface.grass" },
        { "m5-elephant", "zoo.animal.elephant", 2, "rct2.terrain_surface.grass" },
        { "m5-gorilla", "zoo.animal.gorilla", 3, "rct2.terrain_surface.grass" },
        { "m5-white-rhino", "zoo.animal.white_rhino", 2, "rct2.terrain_surface.grass" },
        { "m5-tiger", "zoo.animal.tiger", 2, "rct2.terrain_surface.grass" },
        { "m5-polar-bear", "zoo.animal.polar_bear", 2, "rct2.terrain_surface.sand" },
        { "m5-hippo", "zoo.animal.hippo", 2, "rct2.terrain_surface.grass" },
        { "m5-nile-crocodile", "zoo.animal.nile_crocodile", 2, "rct2.terrain_surface.sand" },
    };

    std::string CaseName(const testing::TestParamInfo<SpeciesCase>& info)
    {
        std::string name(info.param.species.substr(info.param.species.rfind('.') + 1));
        return name;
    }
} // namespace

class ZooSpeciesScenario : public ZooTestFixture, public testing::WithParamInterface<SpeciesCase>
{
protected:
    void build()
    {
        const auto* scenario = FindScriptedScenario(GetParam().scenario);
        ASSERT_NE(scenario, nullptr);
        seed();
        const auto built = scenario->build(gameState(), *context, scenario->defaults);
        ASSERT_TRUE(built.success) << built.error;
        tick(1); // the first zoo tick recomputes enclosures and scans habitats
    }

    std::string_view speciesOf(const Animal& animal)
    {
        const auto* object = context->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
        return object == nullptr ? std::string_view{} : object->GetIdentifier();
    }
};

TEST_P(ZooSpeciesScenario, BuildsAHousedPenOfTheSpecies)
{
    build();
    size_t count = 0;
    for (const auto* animal : EntityList<Animal>())
    {
        EXPECT_EQ(speciesOf(*animal), GetParam().species);
        EXPECT_TRUE(animal->isHoused());
        count++;
    }
    EXPECT_EQ(count, GetParam().animals);

    const auto& enclosures = GetZooState(gameState()).enclosures.all();
    ASSERT_EQ(enclosures.size(), 1u);
    const auto surfaceIndex = context->GetObjectManager().GetLoadedObjectEntryIndex(GetParam().surface);
    ASSERT_NE(surfaceIndex, kObjectEntryIndexNull);
    for (const auto& tile : enclosures.front().tiles)
        EXPECT_EQ(MapGetSurfaceElementAt(tile)->getSurfaceObjectIndex(), surfaceIndex);
}

// Each scripted pen is built to the species' habitat (foliage, terrain, water), so it scores full marks.
TEST_P(ZooSpeciesScenario, PenMeetsTheSpeciesHabitatInFull)
{
    build();
    const auto& zoo = GetZooState(gameState());
    ASSERT_EQ(zoo.enclosures.all().size(), 1u);
    const auto species = context->GetObjectManager().GetLoadedObjectEntryIndex(GetParam().species);
    const auto* targets = zoo.findWelfareTargets(zoo.enclosures.all().front().id, species);
    ASSERT_NE(targets, nullptr);
    EXPECT_EQ(targets->habitat, (HabitatScore{ 255, 255, 255, 255 }));
    EXPECT_EQ(targets->social, 255);
}

// Per-tick motion invariant for every species (game-presentation rules): no step longer than the
// species' walk speed, no climb steeper than the ground allows, never hidden, always on the ground.
// The pens hold water, foliage, troughs and a gate, and the keeper feeds and cleans meanwhile.
TEST_P(ZooSpeciesScenario, AnimalsMoveWithoutTeleportingForTenDays)
{
    build();
    constexpr uint32_t kTicks = 10 * 546;
    std::map<EntityId, CoordsXYZ> previous;
    std::vector<std::string> violations;
    const auto note = [&](std::string what) {
        if (violations.size() < 5)
            violations.push_back(std::move(what));
    };
    // Ground covered, summed over the animals: a tortoise ambles a unit every 20-odd ticks (D-2705), so count units, not
    // ticks with a step.
    int32_t distance = 0;
    for (uint32_t t = 0; t < kTicks; t++)
    {
        tick(1);
        for (const auto* animal : EntityList<Animal>())
        {
            const auto* species = context->GetObjectManager().GetLoadedObject<AnimalObject>(animal->speciesIndex);
            ASSERT_NE(species, nullptr);
            const int32_t walkSpeed = std::max<int32_t>(1, species->getSpecies().gaits.maxStepPerTick());
            const auto now = animal->getLocation();
            if (now.x == kLocationNull)
            {
                note("hidden at tick " + std::to_string(t));
                continue;
            }
            const auto it = previous.find(animal->id);
            if (it != previous.end())
            {
                const auto step = std::abs(now.x - it->second.x) + std::abs(now.y - it->second.y);
                distance += step;
                if (step > walkSpeed)
                    note("moved " + std::to_string(step) + " at tick " + std::to_string(t));
                if (std::abs(now.z - it->second.z) > walkSpeed)
                    note("rose " + std::to_string(now.z - it->second.z) + " at tick " + std::to_string(t));
            }
            previous[animal->id] = now;
        }
    }
    EXPECT_TRUE(violations.empty()) << violations.front();
    EXPECT_GT(distance, 4 * kCoordsXYStep) << "the animals hardly moved: the check proved little";
}

INSTANTIATE_TEST_SUITE_P(EverySpecies, ZooSpeciesScenario, testing::ValuesIn(kSpeciesCases), CaseName);

// M5 compatibility in the harness pens: savanna species share a group, flamingos and tortoises don't.
class ZooMixedPen : public ZooTestFixture
{
protected:
    void build(std::string_view name)
    {
        const auto* scenario = FindScriptedScenario(name);
        ASSERT_NE(scenario, nullptr);
        seed();
        const auto built = scenario->build(gameState(), *context, scenario->defaults);
        ASSERT_TRUE(built.success) << built.error;
        tick(1);
    }

    uint8_t socialTarget(std::string_view species)
    {
        const auto& zoo = GetZooState(gameState());
        const auto index = context->GetObjectManager().GetLoadedObjectEntryIndex(species);
        const auto* targets = zoo.findWelfareTargets(zoo.enclosures.all().front().id, index);
        return targets == nullptr ? 0 : targets->social;
    }
};

TEST_F(ZooMixedPen, CompatibleSpeciesShareAPenAtEase)
{
    build("m5-savanna");
    EXPECT_EQ(socialTarget("zoo.animal.zebra"), 255);
    EXPECT_EQ(socialTarget("zoo.animal.meerkat"), 255);
}

TEST_F(ZooMixedPen, IncompatibleSpeciesAreStressedAndThinkSo)
{
    build("m5-incompatible");
    // Each animal has 1 of its own kind and 2 of the other among 3 housemates.
    EXPECT_EQ(socialTarget("zoo.animal.flamingo"), 255 / 3);
    EXPECT_EQ(socialTarget("zoo.animal.giant_tortoise"), 255 / 3);

    // Social drifts kSocialDriftPerUpdate per 128-tick update: 255 -> 85 needs 43 updates, plus one stagger window.
    tick(128 * 45);
    for (const auto* animal : EntityList<Animal>())
    {
        EXPECT_EQ(animal->social, 255 / 3);
        const auto thoughts = animal->thoughts(nullptr);
        EXPECT_NE(std::find(thoughts.begin(), thoughts.end(), AnimalThought::stressed), thoughts.end());
    }
}

TEST_P(ZooSpeciesScenario, PenHasAGateOntoThePathLoop)
{
    build();
    const auto& zoo = GetZooState(gameState());
    ASSERT_EQ(zoo.enclosures.all().size(), 1u);
    const auto& gates = zoo.enclosures.all().front().gates;
    ASSERT_EQ(gates.size(), 1u);
    // The gate's path tile is the loop tile beside the pen's east column, on a row of the pen: whatever the pen's size.
    const auto& tiles = zoo.enclosures.all().front().tiles;
    ASSERT_FALSE(tiles.empty());
    const auto eastColumn = std::ranges::max(tiles | std::views::transform([](const auto& t) { return t.x; }));
    const auto beside = std::ranges::any_of(
        tiles, [&](const auto& t) { return t.x == eastColumn && t.y == gates.front().pathTile.y; });
    EXPECT_EQ(gates.front().pathTile.x, eastColumn + 1);
    EXPECT_TRUE(beside) << "the gate is on a row of the pen";
    EXPECT_EQ(gates.front().edge, 0); // the path tile's west edge faces the pen
    for (const auto* animal : EntityList<Animal>())
        EXPECT_TRUE(animal->isHoused());
}
