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
#include "FlightInvariants.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"
#include "ZooExhibitFixture.h"

#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/world/tile_element/TileElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/BarrierSecurity.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/entity/FlightPath.h>
#include <openrct2/zoo/paint/Paint.Animal.h>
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

    // The per-tick absolute facts: where the plan puts a flier, how high it may go, the ground and the perch under it.
    FlightSample absoluteSampleOf(uint32_t tick)
    {
        const auto& bird = animal();
        FlightSample sample{ SampleOf(tick, bird), std::nullopt, 0, WalkingZ(CoordsXY{ bird.x, bird.y }), std::nullopt };
        if (bird.state == AnimalState::flying)
        {
            const FlightPlan plan{ bird.flightFrom, bird.flightTo, bird.flightSteps, bird.flightArc, bird.flightCeiling };
            sample.planZ = FlightPosition(plan, bird.flightStep).z;
            sample.limitZ = std::max({ plan.ceiling, plan.from.z, plan.to.z });
        }
        const TileCoordsXY tile{ CoordsXY{ bird.x, bird.y } };
        for (const auto& perch : perches())
            if (perch.tile == tile)
                sample.perchTop = perch.z;
        return sample;
    }

    FlightTrace recordAbsolute(uint32_t ticks)
    {
        FlightTrace trace{ absoluteSampleOf(0) };
        for (uint32_t i = 1; i <= ticks; i++)
        {
            keepFed();
            tick(1);
            trace.push_back(absoluteSampleOf(i));
        }
        return trace;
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

TEST_F(ZooMacawFlight, EveryTickOfAScriptedFlightIsAbsolutelyOnThePlanAndOnItsTile)
{
    buildAviary(true);
    housed({ 4, 5 });
    const auto trace = recordAbsolute(kRoamTicks);

    EXPECT_EQ(FirstOf(FlightViolations(trace)), "");
    AnimalMotionTrace motion;
    for (const auto& s : trace)
        motion.push_back(s.motion);
    EXPECT_EQ(FirstOf(MotionViolations(motion, bounds())), "") << "visible every tick, no teleports";

    std::set<int32_t> perchedAt;
    for (const auto& s : trace)
    {
        // Its tile is the tile that contains its x, y, and that tile is in the aviary.
        const auto tile = TileOf(s.motion);
        EXPECT_EQ(tile.toCoordsXY().x, s.motion.position.x & ~31) << s.motion.tick;
        EXPECT_EQ(tile.toCoordsXY().y, s.motion.position.y & ~31) << s.motion.tick;
        EXPECT_TRUE(tile.x >= kExhibitMin.x && tile.x <= kExhibitMax.x && tile.y >= kExhibitMin.y && tile.y <= kExhibitMax.y)
            << "left the aviary at tick " << s.motion.tick;
        if (s.perchTop.has_value() && s.motion.state != AnimalState::flying && s.motion.position.z == *s.perchTop)
            perchedAt.insert(*s.perchTop);
    }
    // The clearances in the objects: the branch is 24 above the ground, the post 40.
    EXPECT_EQ(perchedAt, (std::set<int32_t>{ kGroundZ + 24, kGroundZ + 40 }));
}

TEST_F(ZooMacawFlight, TheShadowIsUnderTheBirdAtTheGroundOfItsTileOnlyWhileFlying)
{
    buildAviary(true);
    housed({ 4, 5 });
    uint32_t shadowed = 0;
    for (uint32_t i = 0; i < kRoamTicks; i++)
    {
        keepFed();
        tick(1);
        const auto& bird = animal();
        const auto shadow = FlierShadowPosition(bird);
        const auto ground = WalkingZ(CoordsXY{ bird.x, bird.y });
        if (bird.state == AnimalState::flying && bird.z > ground)
        {
            ASSERT_TRUE(shadow.has_value()) << "no shadow in the air at tick " << i;
            EXPECT_EQ(*shadow, (CoordsXYZ{ bird.x, bird.y, ground })) << "tick " << i;
            shadowed++;
        }
        else
        {
            EXPECT_FALSE(shadow.has_value()) << "a shadow on the perch or the floor at tick " << i;
        }
    }
    EXPECT_GT(shadowed, 100u);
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

namespace
{
    FlightSample Flying(uint32_t tick, int32_t x, int32_t z)
    {
        FlightSample s;
        s.motion = { tick, { x, 40, z }, true, AnimalState::flying, AnimalAnimation::fly, 0 };
        s.planZ = z;
        s.limitZ = 300;
        s.groundZ = 100;
        return s;
    }
} // namespace

// The checks must fail where they should before they are trusted on a real trace.
TEST(ZooFlightInvariants, ASyntheticBadFlightBreaksEveryCheck)
{
    const FlightTrace clean{ Flying(0, 100, 130), Flying(1, 101, 134), Flying(2, 102, 138) };
    EXPECT_TRUE(FlightViolations(clean).empty());

    auto offPlan = clean;
    offPlan[1].motion.position.z += 2;
    EXPECT_EQ(FlightViolations(offPlan).size(), 1u) << "z off the plan";

    auto tooHigh = clean;
    tooHigh[1].limitZ = 120;
    EXPECT_FALSE(FlightViolations(tooHigh).empty()) << "above the net";

    auto wrongAnim = clean;
    wrongAnim[1].motion.anim = AnimalAnimation::walk;
    EXPECT_EQ(FlightViolations(wrongAnim).size(), 1u) << "flying with a walk pose";

    FlightTrace landed{ Flying(0, 100, 124) };
    landed[0].motion.state = AnimalState::roaming;
    landed[0].motion.anim = AnimalAnimation::idle;
    landed[0].planZ.reset();
    landed[0].perchTop = 124;
    EXPECT_TRUE(FlightViolations(landed).empty()) << "perched exactly on the top";
    landed[0].motion.position.z = 126;
    EXPECT_EQ(FlightViolations(landed).size(), 1u) << "hovering above the perch";
    landed[0].motion.position.z = 124;
    landed[0].motion.anim = AnimalAnimation::fly;
    EXPECT_EQ(FlightViolations(landed).size(), 1u) << "the fly pose on a perch";
    landed[0].motion.anim = AnimalAnimation::idle;
    landed[0].perchTop.reset();
    EXPECT_EQ(FlightViolations(landed).size(), 1u) << "in mid-air with no perch under it";
    landed[0].motion.position.z = 100;
    EXPECT_TRUE(FlightViolations(landed).empty()) << "on the ground";
}

TEST(ZooFlierShadow, FallsUnderAFlierInTheAirAtTheGroundOfItsTileAndNowhereElse)
{
    Animal bird{};
    bird.x = 170;
    bird.y = 245;
    bird.z = 160;
    bird.state = AnimalState::flying;
    EXPECT_EQ(FlierShadowPosition(bird, 112), (std::optional<CoordsXYZ>{ CoordsXYZ{ 170, 245, 112 } }));

    bird.z = 112;
    EXPECT_FALSE(FlierShadowPosition(bird, 112).has_value()) << "a flier on the ground casts none";
    bird.z = 160;
    bird.state = AnimalState::roaming;
    EXPECT_FALSE(FlierShadowPosition(bird, 112).has_value()) << "a perched bird casts none";
    bird.state = AnimalState::unhoused;
    EXPECT_FALSE(FlierShadowPosition(bird, 112).has_value()) << "an escapee walks";
}

namespace
{
    // The macaw's object.json with `shadowImage` set to `value`, loaded with its images; the loaded species.
    std::optional<AnimalSpecies> LoadWithShadowImage(const json_t& value)
    {
        auto root = Json::ReadFromFile(CommittedObjectJsonPath(kCapybaraObjectId));
        root["properties"]["shadowImage"] = value;
        const auto dir = std::filesystem::temp_directory_path() / "zoo-shadow-image";
        std::filesystem::create_directories(dir);
        Json::WriteToFile((dir / "object.json").string(), root);
        std::filesystem::create_directories(dir / "images");
        for (const auto& entry : std::filesystem::directory_iterator(
                 std::filesystem::path(CommittedObjectJsonPath(kCapybaraObjectId)).parent_path() / "images"))
            std::filesystem::copy_file(
                entry.path(), dir / "images" / entry.path().filename(), std::filesystem::copy_options::overwrite_existing);
        auto object = ObjectFactory::CreateObjectFromJsonFile((dir / "object.json").string(), true);
        std::filesystem::remove_all(dir);
        if (object == nullptr)
            return std::nullopt;
        return static_cast<AnimalObject*>(object.get())->getSpecies();
    }
} // namespace

class ZooShadowImage : public ZooTestFixture
{
};

TEST_F(ZooShadowImage, AnImageIndexInTheTableIsKept)
{
    const auto species = LoadWithShadowImage(json_t(3));
    ASSERT_TRUE(species.has_value());
    ASSERT_TRUE(species->shadowImage.has_value());
    EXPECT_EQ(*species->shadowImage, 3u);
}

TEST_F(ZooShadowImage, AnOutOfRangeOrMistypedShadowImageIsIgnored)
{
    for (const auto& value : { json_t(9999), json_t("shadow"), json_t(-1) })
    {
        const auto species = LoadWithShadowImage(value);
        ASSERT_TRUE(species.has_value()) << value.dump();
        EXPECT_FALSE(species->shadowImage.has_value()) << value.dump();
    }
}

// M21c: the aviary's footpath runs from door to door, so a guest on it must be able to cross a net door. The engine
// connects two path tiles across a wall only when the wall is not in the way (WallInTheWay), and it counted a door as a
// wall, so the path stopped at each door and the guest never got in.
namespace
{
    bool HasPathEdge(const TileCoordsXY& tile, Direction direction)
    {
        const auto* element = MapGetFirstElementAt(tile.toCoordsXY());
        if (element == nullptr)
            return false;
        do
        {
            if (element->getType() == TileElementType::path)
                return (element->asPath()->getEdges() & (1u << direction)) != 0;
        } while (!(element++)->isLastForTile());
        return false;
    }
} // namespace

class ZooAviaryGuestPath : public ZooExhibitFixture
{
};

TEST_F(ZooAviaryGuestPath, AFootpathConnectsAcrossANetDoor)
{
    buildAviary(true);
    // Outside (6, 3), inside (6, 4): the door is on the edge between them, edge 3 of the inside tile.
    EXPECT_TRUE(HasPathEdge({ 6, 3 }, 1)) << "the outside tile leads in";
    EXPECT_TRUE(HasPathEdge({ 6, 4 }, kPathSide)) << "the inside tile leads out";
}

TEST_F(ZooAviaryGuestPath, AFootpathStillStopsAtAPlainFence)
{
    buildAviary(true);
    ASSERT_TRUE(ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                    .fence({ 3, 4 }, kPathSide, kSteelFenceId)
                    .pathLine({ 3, 4 }, { 3, 5 })
                    .finish()
                    .success);
    EXPECT_FALSE(HasPathEdge({ 3, 3 }, 1));
    EXPECT_FALSE(HasPathEdge({ 3, 4 }, kPathSide));
}

// Only the aviary's net door is walked through: a pen gate is also a door that holds animals, but pens have no guest
// path inside, and its path edge stays blocked as before (M21c).
TEST_F(ZooAviaryGuestPath, AFootpathStillStopsAtAPenGate)
{
    buildAviary(true);
    ASSERT_TRUE(ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                    .fence({ 3, 4 }, kPathSide, "zoo.wall.fence_gate")
                    .pathLine({ 3, 4 }, { 3, 5 })
                    .finish()
                    .success);
    EXPECT_FALSE(HasPathEdge({ 3, 3 }, 1));
    EXPECT_FALSE(HasPathEdge({ 3, 4 }, kPathSide));
}
