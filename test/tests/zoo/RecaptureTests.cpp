/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FakeEnclosureMapView.h"
#include "SaveReloadCheck.h"
#include "StaffMotionTrace.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffFireAction.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/care/RecaptureRoute.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// M11 step 7: escaped animals are darted, led home through the gate and let go (D-2107, D-2111, D-2112).
namespace
{
    bool Crosses(const std::vector<TileCoordsXY>& route, const TileCoordsXY& start, int32_t fromX, int32_t toX)
    {
        auto previous = start;
        for (const auto& tile : route)
        {
            if (previous.x == fromX && tile.x == toX)
                return true;
            previous = tile;
        }
        return false;
    }
} // namespace

TEST(ZooRecaptureRoute, RouteRespectsWallsAndTerrain)
{
    // A wall between columns 4 and 5 from y 0 to 6: the only way east is round its end at y 7.
    FakeEnclosureMapView map{ 12, 8 };
    for (int32_t y = 0; y <= 6; y++)
        map.wall({ 5, y }, kWest);
    const TileCoordsXY from{ 1, 3 };
    const TileCoordsXY to{ 9, 3 };
    const auto route = RecaptureRoute(map, from, to, kMinAnimalBarrierStrength);
    ASSERT_TRUE(route.has_value());
    EXPECT_EQ(route->back(), to);
    auto previous = from;
    for (const auto& tile : *route)
    {
        EXPECT_EQ(std::abs(tile.x - previous.x) + std::abs(tile.y - previous.y), 1) << "one orthogonal step at a time";
        if (previous.x == 4 && tile.x == 5)
            EXPECT_EQ(tile.y, 7) << "the wall is only passed at its end";
        previous = tile;
    }
    EXPECT_TRUE(Crosses(*route, from, 4, 5));
    EXPECT_TRUE(RecaptureRoute(map, from, from, kMinAnimalBarrierStrength)->empty());

    // Deep water, then track, over the gap close the way.
    map.water({ 5, 7 }, 40);
    EXPECT_FALSE(RecaptureRoute(map, from, to, kMinAnimalBarrierStrength).has_value());
    map.water({ 5, 7 }, 0).track({ 4, 7 });
    EXPECT_FALSE(RecaptureRoute(map, from, to, kMinAnimalBarrierStrength).has_value());

    // Bounded: nothing beyond the search radius.
    FakeEnclosureMapView wide{ 80, 3 };
    EXPECT_EQ(RecaptureRoute(wide, { 0, 1 }, { kRecaptureRadiusTiles, 1 }, kMinAnimalBarrierStrength)->size(),
              static_cast<size_t>(kRecaptureRadiusTiles));
    EXPECT_FALSE(RecaptureRoute(wide, { 0, 1 }, { kRecaptureRadiusTiles + 1, 1 }, kMinAnimalBarrierStrength).has_value());
}

TEST(ZooRecaptureRoute, HomeInvalidWhenOpenOrGateless)
{
    const TileCoordsXY home{ 3, 3 };
    const TileCoordsXY animal{ 8, 3 };
    FakeEnclosureMapView gated{ 12, 8 };
    gated.fenceRect({ 2, 2 }, { 4, 4 }).gate({ 4, 3 }, kEast).path({ 5, 3 });
    const auto pen = FindHomePen(gated, home, kMinAnimalBarrierStrength, animal);
    ASSERT_TRUE(pen.has_value());
    EXPECT_EQ(pen->gate.pathTile.x, 5);
    EXPECT_EQ(pen->gate.edge, kWest) << "the edge of the path tile that faces the pen";
    EXPECT_EQ(pen->tiles.size(), 9u);

    FakeEnclosureMapView open{ 12, 8 };
    open.fenceRect({ 2, 2 }, { 4, 4 }).gate({ 4, 3 }, kEast).path({ 5, 3 }).clearWalls({ 3, 2 });
    EXPECT_FALSE(FindHomePen(open, home, kMinAnimalBarrierStrength, animal).has_value()) << "an open pen is no home";

    FakeEnclosureMapView gateless{ 12, 8 };
    gateless.fenceRect({ 2, 2 }, { 4, 4 }).path({ 5, 3 });
    EXPECT_FALSE(FindHomePen(gateless, home, kMinAnimalBarrierStrength, animal).has_value()) << "no way in";

    // The animal walled in somewhere else cannot reach the gate.
    FakeEnclosureMapView apart{ 12, 8 };
    apart.fenceRect({ 2, 2 }, { 4, 4 }).gate({ 4, 3 }, kEast).path({ 5, 3 }).fenceRect({ 7, 2 }, { 9, 4 });
    EXPECT_FALSE(FindHomePen(apart, home, kMinAnimalBarrierStrength, animal).has_value());

    // Walls weaker than the species needs leave the pen open to it (D-1406).
    EXPECT_FALSE(FindHomePen(gated, home, 2, animal).has_value());
}

// The m1 pen (11-15 x 14-18) with its gate onto the path loop at (16, 16) and its keeper; one capybara loose at
// (20, 16), east of the loop.
class ZooRecapture : public ZooTestFixture
{
protected:
    static constexpr uint32_t kRecaptureTicks = 12000;
    static constexpr TileCoordsXY kGateInside{ 15, 16 };
    static constexpr TileCoordsXY kGatePath{ 16, 16 };
    static constexpr TileCoordsXY kHome{ 13, 16 };
    static constexpr TileCoordsXY kLoose{ 20, 16 };

    void build(uint32_t keepers = 1)
    {
        auto* module = dynamic_cast<ZooModule*>(context->GetSimModules().find(ZooModule::kId));
        ASSERT_NE(module, nullptr);
        _module = module;
        const auto* scenario = FindScriptedScenario("m1-capybara");
        ASSERT_NE(scenario, nullptr);
        auto options = scenario->defaults;
        options.gate = true;
        options.keepers = keepers;
        seed();
        const auto built = scenario->build(gameState(), *context, options);
        ASSERT_TRUE(built.success) << built.error;
        tick(1);
    }

    // Care rolls off and nobody ill, so only the escape matters (the deadline test keeps the daily pass on).
    void withoutCareRolls()
    {
        _module->setCareSettings({ .enabled = false });
        for (auto* animal : Animals())
            animal->condition = AnimalCondition::none;
    }

    Animal* letOneOut()
    {
        auto* animal = Animals().front();
        const auto centre = kLoose.toCoordsXY().toTileCentre();
        animal->moveTo({ centre, TileElementHeight(centre) });
        animal->enclosure = EnclosureId::GetNull();
        animal->homeTile = kHome;
        zoo().enclosuresDirty = true;
        return animal;
    }

    void stockFood()
    {
        for (const auto& pen : zoo().enclosures.all())
            zoo().enclosures.addFood(pen.id, 1000);
    }

    ZooState& zoo()
    {
        return GetZooState(gameState());
    }

    std::vector<std::string> news()
    {
        std::vector<std::string> texts;
        for (const auto& item : gameState().park.newsItems.queue)
            if (!item.isEmpty())
                texts.push_back(item.text);
        return texts;
    }

    static std::vector<Animal*> Animals()
    {
        std::vector<Animal*> list;
        for (auto* animal : EntityList<Animal>())
            list.push_back(animal);
        return list;
    }

    static Staff* Keeper()
    {
        for (auto* staff : EntityList<Staff>())
            if (staff->assignedStaffType == StaffType::zookeeper)
                return staff;
        return nullptr;
    }

    static bool InPen(const TileCoordsXY& tile)
    {
        return tile.x >= 11 && tile.x <= 15 && tile.y >= 14 && tile.y <= 18;
    }

    static bool Recapturing(const Staff& keeper)
    {
        return keeper.state == PeepState::tendingEnclosure && PenVisit::KindOf(keeper) == PenVisit::TaskKind::recapture;
    }

    static bool Housed(const Animal& animal)
    {
        return animal.isHoused() && !animal.enclosure.IsNull() && animal.carerId.IsNull();
    }

    ZooModule* _module{};
};

TEST_F(ZooRecapture, KeeperDartsLeadsAndReleases)
{
    ASSERT_NO_FATAL_FAILURE(build());
    withoutCareRolls();
    stockFood();
    clearDung();
    auto* animal = letOneOut();
    const auto animalId = animal->id;
    auto* keeper = Keeper();
    ASSERT_NE(keeper, nullptr);

    StaffMotionTrace keeperTrace(*keeper, InPen, kGateInside, kGatePath);
    StaffMotionTrace animalTrace(*animal, InPen, kGateInside, kGatePath);
    bool sawSedated = false;
    bool sawLed = false;
    int32_t keeperMaxStep = 0;
    std::vector<std::string> ledFaster;
    bool done = false;
    for (uint32_t t = 0; t < kRecaptureTicks && !done; t++)
    {
        tickWithoutDung(1);
        animal = gameState().entities.getEntity<Animal>(animalId);
        ASSERT_NE(animal, nullptr) << "the escapee stays in the park";
        keeperTrace.observe(t);
        animalTrace.observe(t);
        keeperMaxStep = std::max(keeperMaxStep, keeperTrace.lastStep());
        sawSedated = sawSedated || animal->state == AnimalState::sedated;
        if (animal->state == AnimalState::led)
        {
            sawLed = true;
            EXPECT_EQ(animal->carerId, keeper->id);
            if (animalTrace.lastStep() > keeperMaxStep && ledFaster.size() < 5)
                ledFaster.push_back("led animal outpaced its keeper at tick " + std::to_string(t));
        }
        done = Housed(*animal) && !keeperTrace.inPen() && !Recapturing(*keeper);
    }

    EXPECT_TRUE(keeperTrace.violations().empty()) << keeperTrace.firstViolation();
    EXPECT_TRUE(animalTrace.violations().empty()) << animalTrace.firstViolation();
    EXPECT_TRUE(ledFaster.empty()) << ledFaster.front();
    EXPECT_TRUE(sawSedated);
    EXPECT_TRUE(sawLed);
    EXPECT_TRUE(animalTrace.wentIn()) << "the animal walked in through the gate";
    EXPECT_TRUE(done) << "housed again and the keeper back out";
    EXPECT_TRUE(InPen(TileCoordsXY{ CoordsXY{ animal->x, animal->y } }));
    EXPECT_EQ(zoo().careTotals.recaptures, 1u);
}

TEST_F(ZooRecapture, AbortLeavesAnimalInPlace)
{
    ASSERT_NO_FATAL_FAILURE(build());
    withoutCareRolls();
    stockFood();
    clearDung();
    auto* animal = letOneOut();
    auto* keeper = Keeper();
    ASSERT_NE(keeper, nullptr);
    // Fire the keeper mid-stride, while the animal is walking behind it.
    auto previous = animal->getLocation();
    for (uint32_t t = 0; t < kRecaptureTicks; t++)
    {
        tickWithoutDung(1);
        const auto now = animal->getLocation();
        const bool moved = now != previous;
        previous = now;
        if (animal->state == AnimalState::led && moved)
            break;
    }
    ASSERT_EQ(animal->state, AnimalState::led) << "the keeper is leading it home";
    const auto before = animal->getLocation();

    GameActions::StaffFireAction fire(keeper->id);
    gInUpdateCode = true;
    ASSERT_EQ(GameActions::Execute(&fire, gameState()).error, GameActions::Status::ok);
    gInUpdateCode = false;
    tickWithoutDung(1);

    EXPECT_EQ(animal->state, AnimalState::unhoused);
    EXPECT_TRUE(animal->carerId.IsNull());
    EXPECT_EQ(animal->getLocation(), before) << "let go where it stood";
    EXPECT_EQ(zoo().careTotals.recaptures, 0u);
}

TEST_F(ZooRecapture, DeadlineRemovesWithNews)
{
    ASSERT_NO_FATAL_FAILURE(build(0));
    auto* animal = letOneOut();
    const auto id = animal->id;
    bool announced = false;
    // Day by day, so the news is read the day it is queued.
    for (uint32_t day = 0; day <= kEscapeDeadlineDays + 1 && gameState().entities.getEntity<Animal>(id) != nullptr; day++)
    {
        tickDays(1);
        const auto texts = news();
        announced = announced || std::any_of(texts.begin(), texts.end(), [](const std::string& text) {
            return text.find("sanctuary") != std::string::npos;
        });
    }

    EXPECT_EQ(gameState().entities.getEntity<Animal>(id), nullptr) << "removed at the deadline";
    EXPECT_TRUE(announced) << "a news item says where it went";
    EXPECT_EQ(zoo().careTotals.escapeesRemoved, 1u);
    EXPECT_EQ(zoo().lifecycleTotals.deaths, 0u) << "not a death";
}

TEST_F(ZooRecapture, RecaptureBeatsFeeding)
{
    // The pen starts with no food: without the escapee the keeper would go and feed it first.
    ASSERT_NO_FATAL_FAILURE(build());
    withoutCareRolls();
    clearDung();
    letOneOut();
    auto* keeper = Keeper();
    ASSERT_NE(keeper, nullptr);

    std::vector<std::string> jobs;
    std::string current;
    for (uint32_t t = 0; t < kRecaptureTicks && jobs.size() < 2; t++)
    {
        tickWithoutDung(1);
        std::string job;
        if (keeper->state == PeepState::feedingAnimals)
            job = "feed";
        else if (Recapturing(*keeper))
            job = "recapture";
        if (!job.empty() && job != current)
            jobs.push_back(job);
        current = job;
    }

    EXPECT_EQ(jobs, (std::vector<std::string>{ "recapture", "feed" }));
}

// C1 (M11 step 10): a save taken while the keeper leads the escapee home plays on exactly as the unbroken game,
// through the gate and the release.
TEST_F(ZooRecapture, ReloadMidLeadMatchesUnbroken)
{
    // The lead home is about seven tiles at a capybara's walk, 0.23 tiles a second (M17): some 1200 ticks, so twice that.
    constexpr uint32_t kTicksAfterSave = 2400;
    ASSERT_NO_FATAL_FAILURE(build());
    withoutCareRolls();
    stockFood();
    clearDung();
    const auto animalId = letOneOut()->id;
    uint32_t t = 0;
    for (; t < kRecaptureTicks; t++)
    {
        tickWithoutDung(1);
        if (gameState().entities.getEntity<Animal>(animalId)->state == AnimalState::led)
            break;
    }
    ASSERT_LT(t, kRecaptureTicks) << "the keeper is leading the escapee home";
    ExpectReloadMatchesUnbroken(*context, kTicksAfterSave);
    EXPECT_TRUE(Housed(*gameState().entities.getEntity<Animal>(animalId))) << "the lead ended within the checked ticks";
}
