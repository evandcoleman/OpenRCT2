/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M17 (D-2701..D-2706): animal gaits, a walk cycle driven by distance, and calm wandering, checked on a per-tick
// trace of each species in the fixture pen (game-presentation rules: motion bugs get a fixture and permanent
// invariants). The expected gaits and stride come from the committed object.json, so the data is the spec.

#include "AnimalMotionTrace.h"
#include "ZooAnimalFixture.h"
#include "ZooTestData.h"

#include <cmath>
#include <cstdlib>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kTroughObject = "zoo.scenery_small.water_trough";
    constexpr std::string_view kSteelFence = "zoo.wall.fence_steel";
    // Six game-minutes of wandering: several hop-and-pause cycles even for the tortoise.
    constexpr uint32_t kWanderTicks = 14400;
    // Corner to far corner of the 4x4 pen at the tortoise's walk, with room to spare.
    constexpr uint32_t kMaxTicksToWater = 24000;
    // A pause is at least a game-second; a hop covers at most three tiles.
    constexpr uint32_t kMinPauseTicks = 40;
    constexpr int32_t kMaxHopUnits = 3 * 32;
    constexpr double kMaxMovingShare = 0.5;

    struct SpeciesMotion
    {
        double amble{};
        double walk{};
        double run{};
        double stride{};
        uint8_t walkFrames{};
    };

    SpeciesMotion CommittedMotion(std::string_view objectId)
    {
        const auto root = Json::ReadFromFile(CommittedObjectJsonPath(objectId));
        const auto& properties = root.at("properties");
        const auto& gaits = properties.at("gaits");
        return {
            gaits.at("amble").get<double>(),
            gaits.at("walk").get<double>(),
            gaits.at("run").get<double>(),
            properties.at("walkStride").get<double>(),
            static_cast<uint8_t>(properties.at("animations").at("walk").at("frameOffsets").size()),
        };
    }

    int32_t MaxStepPerTick(const SpeciesMotion& motion)
    {
        return static_cast<int32_t>(std::ceil(UnitsPerTick(std::max({ motion.amble, motion.walk, motion.run }))));
    }

    std::string TraceName(std::string_view objectId, std::string_view scenario)
    {
        return std::string(objectId.substr(objectId.rfind('.') + 1)) + "-" + std::string(scenario);
    }
} // namespace

class ZooAnimalMotion : public ZooAnimalFixture, public testing::WithParamInterface<std::string_view>
{
protected:
    ObjectEntryIndex species = kObjectEntryIndexNull;
    EnclosureId home = EnclosureId::GetNull();
    EntityId animalId = EntityId::GetNull();
    SpeciesMotion motion;

    void SetUp() override
    {
        ZooAnimalFixture::SetUp();
        motion = CommittedMotion(GetParam());
    }

    void buildPen(const TileCoordsXY& start)
    {
        // The fixture pen behind steel, which holds every species (zebras and tortoises push through rope).
        auto result = ScriptedParkBuilder(gameState(), *context)
                          .map(16, 16)
                          .flatLand(14)
                          .ownAll()
                          .fenceRect(kEnclosureMin, kEnclosureMax, kSteelFence)
                          .pathLine({ 3, 3 }, { 8, 3 })
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
        species = loadSpeciesObject(GetParam());
        ASSERT_NE(species, kObjectEntryIndexNull);
        home = encloseAround({ 5, 5 });
        ASSERT_FALSE(home.IsNull());
        auto* animal = spawnAnimal(start, home, species);
        ASSERT_NE(animal, nullptr);
        animalId = animal->id;
    }

    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }

    // Ticks until `done` holds or `maxTicks` pass; `beforeTick` runs before each tick.
    AnimalMotionTrace record(
        uint32_t maxTicks, const std::function<bool()>& done = [] { return false; },
        const std::function<void(Animal&)>& beforeTick = [](Animal&) {})
    {
        AnimalMotionTrace trace;
        trace.push_back(SampleOf(0, animal()));
        for (uint32_t i = 1; i <= maxTicks && !done(); i++)
        {
            beforeTick(animal());
            tick(1);
            trace.push_back(SampleOf(i, animal()));
        }
        return trace;
    }

    void saveIfAsked(const AnimalMotionTrace& trace, std::string_view scenario)
    {
        if (const char* dir = std::getenv("ZOO_MOTION_TRACE_DIR"); dir != nullptr)
            WriteTraceCsv(trace, std::string(dir) + "/" + TraceName(GetParam(), scenario) + ".csv");
    }
};

TEST_P(ZooAnimalMotion, WandersAtAnAmbleWithPausesAndGrazing)
{
    buildPen({ 5, 5 });
    // Fed and watered throughout, so every move is wandering.
    const auto trace = record(kWanderTicks, [] { return false; }, [](Animal& a) {
        a.fullness = Animal::kMaxNeed;
        a.thirst = Animal::kMaxNeed;
    });
    saveIfAsked(trace, "wander");

    const auto roaming = [](const AnimalMotionSample& s) { return s.state == AnimalState::roaming; };
    EXPECT_EQ(FirstOf(GaitSpeedViolations(trace, roaming, UnitsPerTick(motion.amble))), "") << "(a) amble speed";
    EXPECT_EQ(FirstOf(FootSlideViolations(trace, motion.walkFrames, motion.stride)), "") << "(b) foot slide";

    const auto pacing = PacingOf(trace);
    EXPECT_GE(pacing.hops, 2u) << "(c) it wanders at all";
    EXPECT_LE(pacing.movingShare, kMaxMovingShare) << "(c) mostly standing or grazing";
    EXPECT_LE(pacing.longestHop, kMaxHopUnits) << "(c) a pause at least every three tiles";
    EXPECT_GE(pacing.shortestPause, kMinPauseTicks) << "(c) pauses last";
    EXPECT_TRUE(pacing.grazed) << "(c) grazes between hops";
    EXPECT_TRUE(pacing.stoodIdle) << "(c) also stands idle";
    EXPECT_GT(TilesVisited(trace), 1u) << "(c) wanders off its own tile";

    EXPECT_EQ(FirstOf(TeleportViolations(trace, MaxStepPerTick(motion))), "") << "(d) no teleports";
}

TEST_P(ZooAnimalMotion, WalksToWaterAtItsWalkGait)
{
    buildPen({ 4, 4 });
    auto result = ScriptedParkBuilder(gameState(), *context).scenery({ 7, 7 }, kTroughObject).finish();
    ASSERT_TRUE(result.success) << result.error;
    tick(1);
    animal().fullness = Animal::kMaxNeed;
    animal().thirst = 0;

    const auto trace = record(kMaxTicksToWater, [this] { return animal().state == AnimalState::drinking; });
    saveIfAsked(trace, "water");
    ASSERT_EQ(animal().state, AnimalState::drinking) << "reached the trough";

    const auto toWater = [](const AnimalMotionSample& s) { return s.state == AnimalState::goingToWater; };
    EXPECT_EQ(FirstOf(GaitSpeedViolations(trace, toWater, UnitsPerTick(motion.walk))), "") << "(a) walk speed";
    EXPECT_EQ(FirstOf(FootSlideViolations(trace, motion.walkFrames, motion.stride)), "") << "(b) foot slide";
    EXPECT_EQ(FirstOf(TeleportViolations(trace, MaxStepPerTick(motion))), "") << "(d) no teleports";
}

INSTANTIATE_TEST_SUITE_P(
    EverySpecies, ZooAnimalMotion, testing::ValuesIn(kSpeciesObjectIds),
    [](const testing::TestParamInfo<std::string_view>& info) {
        const auto id = info.param;
        auto name = std::string(id.substr(id.rfind('.') + 1));
        std::erase(name, '_');
        return name;
    });
