/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M29c: a vet reaches every sick animal whose pen gate it can walk to, and a keeper every pen it has work in. Before, a vet chose the patient whose gate was
// nearest as the crow flies and walked with the staff pathfinder, which sees eight junctions ahead and scores tiles by
// straight-line distance: a gate behind a wall of pens pulled every vet to the nearest point on the wrong side, where it
// loitered for weeks (5 of 13 occupied gates on the Bronx replica, illness deaths on seed 1).

#include "ZooTestFixture.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <openrct2/zoo/staff/FootpathRoute.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <optional>
#include <string>
#include <unistd.h>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    namespace fs = std::filesystem;

    std::string FixturePath(const char* name)
    {
        return std::string(ZOO_TEST_DATA_DIR) + "/layouts/" + name;
    }

    // Direction: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
    TileCoordsXY Across(const TileCoordsXY& tile, Direction edge)
    {
        constexpr TileCoordsXY kStep[4] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };
        return { tile.x + kStep[edge].x, tile.y + kStep[edge].y };
    }

    std::optional<int32_t> LowestPathHeight(const TileCoordsXY& tile)
    {
        std::optional<int32_t> lowest;
        for (const auto* path : TileElementsView<PathElement>(tile))
            if (!lowest.has_value() || path->baseHeight < *lowest)
                lowest = path->baseHeight;
        return lowest;
    }

    // Where a walker on the path element `from` lands stepping onto `to`, by the engine's own rule
    // (Peep::PerformNextAction): the first path element there within two units below to one above the height it leaves
    // at. Written out here rather than borrowed from the vet's route search, so the two cannot share a mistake.
    std::optional<FootpathRoute::Node> EngineStepOnto(const FootpathRoute::Node& from, const TileCoordsXY& to)
    {
        if (std::abs(to.x - from.x) + std::abs(to.y - from.y) != 1)
            return std::nullopt;
        int32_t leaveZ = from.z;
        for (const auto* path : TileElementsView<PathElement>(TileCoordsXY{ from.x, from.y }))
        {
            if (path->baseHeight != from.z || !path->isSloped())
                continue;
            const auto rise = CoordsDirectionDelta[path->getSlopeDirection()];
            if (TileCoordsXY{ from.x + rise.x / kCoordsXYStep, from.y + rise.y / kCoordsXYStep } == to)
                leaveZ = from.z + 2;
        }
        for (const auto* path : TileElementsView<PathElement>(to))
            if (path->baseHeight >= leaveZ - 2 && path->baseHeight <= leaveZ + 1)
                return FootpathRoute::Node{ to.x, to.y, path->baseHeight };
        return std::nullopt;
    }

    Staff* FirstVet()
    {
        for (auto* staff : EntityList<Staff>())
            if (staff->assignedStaffType == StaffType::vet)
                return staff;
        return nullptr;
    }

    void ClearConditions()
    {
        for (auto* animal : EntityList<Animal>())
        {
            animal->condition = AnimalCondition::none;
            animal->conditionDays = 0;
        }
    }
} // namespace

class ZooStaffRouteFixture : public ZooTestFixture
{
protected:
    fs::path scratch() const
    {
        return fs::temp_directory_path() / ("zoo-staff-route-" + std::to_string(::getpid()));
    }

    void SetUp() override
    {
        ZooTestFixture::SetUp();
        fs::remove_all(scratch());
        fs::create_directories(scratch());
    }

    void TearDown() override
    {
        fs::remove_all(scratch());
        ZooTestFixture::TearDown();
    }

    void disableCareRolls()
    {
        auto* module = dynamic_cast<ZooModule*>(context->GetSimModules().find(ZooModule::kId));
        ASSERT_NE(module, nullptr);
        module->setCareSettings({ .enabled = false });
    }

    void buildLayout(const char* name, ParkLayout& layout)
    {
        auto parsed = ParseLayoutFile(FixturePath(name));
        ASSERT_TRUE(parsed.errors.empty()) << FormatLayoutError(name, parsed.errors.front());
        layout = std::move(parsed.layout);
        const auto built = BuildLayoutPark(gameState(), *context, layout);
        ASSERT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
        tick(1);
    }

    // Puts a staff member down on the path on `tile`, as a player's drop does.
    void dropOn(Staff& staff, const TileCoordsXY& tile)
    {
        const auto z = LowestPathHeight(tile);
        ASSERT_TRUE(z.has_value()) << "no path at " << tile.x << "," << tile.y;
        staff.pickup();
        ASSERT_EQ(staff.place(TileCoordsXYZ{ tile.x, tile.y, *z }, true).error, GameActions::Status::ok);
    }
};

class ZooVetRoute : public ZooStaffRouteFixture
{
};

class ZooKeeperRoute : public ZooStaffRouteFixture
{
protected:
    Staff* hireKeeper()
    {
        GameActions::StaffHireNewAction action(true, StaffType::zookeeper, kObjectEntryIndexNull, 0);
        gInUpdateCode = true;
        const auto result = GameActions::Execute(&action, gameState());
        gInUpdateCode = false;
        EXPECT_EQ(result.error, GameActions::Status::ok) << result.getErrorMessage();
        if (result.error != GameActions::Status::ok)
            return nullptr;
        return gameState().entities.getEntity<Staff>(result.getData<GameActions::StaffHireNewActionResult>().StaffEntityId);
    }
};

// The fixture (vet-detour.json): a row of pens, y 11-23. The west pen's gate (8,11) opens north onto a path on y 10
// that joins the rest of the park only at its far end: down x 40 to a path on y 34, which reaches the vet's side by way of
// a small grid of paths right under the pen (x 4-12, y 24-30). From the grid the gate is 98 steps on foot (south, east,
// north, west), past fifteen junctions. The staff pathfinder sees eight junctions ahead and scores where its search stops
// by straight-line distance, so the grid always looked closest and the old vet circled it for good (still ill after 40
// days in the fixture's history).
TEST_F(ZooVetRoute, TreatsAPatientWhoseGateIsBehindARowOfPens)
{
    // A staff member walks a path tile in about 43 ticks (measured on this route: 98 tiles in 4,200 ticks), so the walk
    // is about 4,200 ticks; the visit (in through the gate, across to the zebra, three loops of the treatment animation)
    // took about 300 more, under a day (528 ticks: the date advances a month every 16,384 ticks, 31 days to a month). That
    // is about 8.5 days; 10 leaves a day and a half for the walk's turns and the zebra's wandering.
    constexpr uint32_t kDaysToTreat = 10;
    ASSERT_NO_FATAL_FAILURE(disableCareRolls());
    ParkLayout layout;
    ASSERT_NO_FATAL_FAILURE(buildLayout("vet-detour.json", layout));
    ClearConditions();
    auto* vet = FirstVet();
    ASSERT_NE(vet, nullptr);
    ASSERT_NO_FATAL_FAILURE(dropOn(*vet, { 8, 24 }));

    std::vector<Animal*> patients;
    for (auto* animal : EntityList<Animal>())
        patients.push_back(animal);
    ASSERT_EQ(patients.size(), 1u);
    const auto patientId = patients.front()->id;
    patients.front()->condition = AnimalCondition::ill;

    tickDays(kDaysToTreat);
    const auto* patient = gameState().entities.getEntity<Animal>(patientId);
    ASSERT_NE(patient, nullptr);
    EXPECT_EQ(patient->condition, AnimalCondition::none)
        << "the zebra behind the row of pens was still ill after " << kDaysToTreat << " days; the vet is at "
        << vet->nextLoc.x / kCoordsXYStep << "," << vet->nextLoc.y / kCoordsXYStep;
    EXPECT_EQ(GetZooState(gameState()).careTotals.treatments, 1u);
}

// The permanent walk invariant: on the replica, from the path in front of the entrance, the vet's own navigation
// (Staff::doPathFinding, one footpath step a call, the step taken as the engine takes it) reaches the gate of every pen
// that holds an animal. One patient and one vet at a time; the walk gives up after more steps than the park has path
// tiles.
TEST_F(ZooVetRoute, BronxV0VetReachesEveryOccupiedPenGateFromTheEntrance)
{
    ASSERT_NO_FATAL_FAILURE(disableCareRolls());
    ParkLayout layout;
    ASSERT_NO_FATAL_FAILURE(buildLayout("bronx-v0.json", layout));
    auto* vet = FirstVet();
    ASSERT_NE(vet, nullptr);
    // The walk is this vet's alone: every other vet is in the player's hand, so none is nearer the patient.
    for (auto* staff : EntityList<Staff>())
        if (staff != vet && staff->assignedStaffType == StaffType::vet)
            staff->pickup();
    ASSERT_EQ(layout.entrances.size(), 1u);
    const auto front = Across(layout.entrances.front().tile, layout.entrances.front().facing);
    const auto frontZ = LowestPathHeight(front);
    ASSERT_TRUE(frontZ.has_value());

    const size_t pathTiles = countPathTiles();
    const auto& registry = GetZooState(gameState()).enclosures;
    std::vector<std::string> missed;
    size_t pens = 0;
    for (const auto& pen : registry.all())
    {
        Animal* patient = nullptr;
        for (auto* animal : EntityList<Animal>())
            if (animal->enclosure == pen.id && animal->isHoused() && patient == nullptr)
                patient = animal;
        if (patient == nullptr || pen.gates.empty())
            continue;
        pens++;
        ClearConditions();
        patient->condition = AnimalCondition::ill;
        dropOn(*vet, front);
        // Vets choose their way while patrolling; a drop leaves the vet falling until the next tick lands it.
        vet->setState(PeepState::patrolling);

        FootpathRoute::Node here{ front.x, front.y, *frontZ };
        bool reached = false;
        const char* stop = "ran out of steps";
        for (size_t step = 0; step <= pathTiles && !reached; step++)
        {
            vet->nextLoc = { here.x * kCoordsXYStep, here.y * kCoordsXYStep, here.z * kCoordsZStep };
            vet->setNextFlags(0, false, false);
            // Each step is a tick of its own, as in play: the vets' patients are worked out once a tick.
            gameState().currentTicks++;
            if (vet->doPathFinding())
            {
                stop = "set no destination";
                break;
            }
            if (vet->state == PeepState::tendingEnclosure)
            {
                reached = true;
                break;
            }
            const auto taken = EngineStepOnto(here, TileCoordsXY{ vet->getDestination() });
            if (!taken.has_value())
            {
                stop = "headed off the path";
                break;
            }
            here = *taken;
        }
        if (!reached)
            missed.push_back(
                "pen " + std::to_string(pen.id.ToUnderlying()) + " (gate path " + std::to_string(pen.gates.front().pathTile.x)
                + "," + std::to_string(pen.gates.front().pathTile.y) + "): " + stop + ", stopped at "
                + std::to_string(here.x) + "," + std::to_string(here.y));
        if (vet->state == PeepState::tendingEnclosure)
            PenVisit::Release(*vet);
        for (auto* animal : EntityList<Animal>())
            if (animal->carerId == vet->id)
                animal->releaseFromCarer();
    }
    EXPECT_GT(pens, 0u);
    std::string text;
    for (const auto& line : missed)
        text += "\n  " + line;
    EXPECT_TRUE(missed.empty()) << missed.size() << " of " << pens << " occupied pens' gates not reached:" << text;
}

// Thirty days of the replica on the seeds that showed the trap (seed 1: an animal ill for 20 days, then dead; seed 10: an
// animal ill and untreated at day 30). With care rolls on, both vets working and keepers about, no animal dies of illness
// and none stays ill longer than kMaxIllDays.
//
// kMaxIllDays: the longest walk is set by the layout, not the vet. Pen 3's gate (15,80) sits on a cul-de-sac behind a wall
// of pens, 183 steps on foot from the corridor on y 68 where the nearer vet roams on seed 1. Over the replica's sloped
// paths a vet covers a tile in about 47 ticks, so the walk alone is about 8,600 ticks, 16.3 days at 528 ticks a day, and
// with the visit and the day count's rounding the animal is treated on its 18th ill day. 19 days allows that and stays
// under the 20 days an ill animal took to die on seed 1.
TEST_F(ZooVetRoute, BronxV0ThirtyDaysLeaveNoIllnessDeathsOrLongIllness)
{
    constexpr uint32_t kDays = 30;
    constexpr uint16_t kMaxIllDays = 19;
    const auto parkPath = (scratch() / "bronx-v0.park").string();
    const auto errors = WriteLayoutPark(*context, FixturePath("bronx-v0.json"), parkPath);
    ASSERT_TRUE(errors.empty()) << FormatLayoutError("bronx-v0.json", errors.front());
    for (const uint64_t seed : { 1u, 10u })
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        uint16_t maxIllDays = 0;
        uint32_t longestId = 0;
        ZooSimConfig config;
        config.source = parkPath;
        config.days = kDays;
        config.seed = seed;
        config.traceSink = [&](GameState_t&) {
            for (const auto* animal : EntityList<Animal>())
                if (animal->condition != AnimalCondition::none && animal->conditionDays > maxIllDays)
                {
                    maxIllDays = animal->conditionDays;
                    longestId = animal->id.ToUnderlying();
                }
        };
        const auto result = RunZooSim(*context, config);
        ASSERT_TRUE(result.success) << result.error;
        std::printf(
            "[ bronx-v0 seed %llu ] animals %u, illness deaths %u, illnesses %u, treatments %u, longest illness %u days\n",
            static_cast<unsigned long long>(seed), result.daily.empty() ? 0u : result.daily.back().animals,
            result.final.care.illnessDeaths, result.final.care.illnesses, result.final.care.treatments, maxIllDays);
        EXPECT_EQ(result.final.care.illnessDeaths, 0u);
        EXPECT_LE(maxIllDays, kMaxIllDays) << "animal " << longestId << " stayed ill " << maxIllDays << " days";
    }
}

namespace
{
    // Gives the vet a patrol of the tile rectangle [from, to] (rounded out to the game's patrol cells).
    void PatrolOnly(Staff& vet, const TileCoordsXY& from, const TileCoordsXY& to)
    {
        vet.clearPatrolArea();
        vet.setPatrolArea(MapRange(from.toCoordsXY(), to.toCoordsXY()), true);
    }
} // namespace

// Review fix (M29c): a pen with two gates, the near one (8,24) outside the vet's patrol and the far one (8,10) inside it.
// The search from both gates at once marked each tile with the gate whose wave got there first, so the vet, nearer the
// near gate, was only ever offered that one, refused it for its patrol, and never took the patient by the far gate.
TEST_F(ZooVetRoute, TakesAPatientByTheGateItsPatrolCoversWhenAnotherGateIsNearer)
{
    // As TreatsAPatientWhoseGateIsBehindARowOfPens: the far gate is the same 98-step walk round from the grid.
    constexpr uint32_t kDaysToTreat = 10;
    ASSERT_NO_FATAL_FAILURE(disableCareRolls());
    ParkLayout layout;
    ASSERT_NO_FATAL_FAILURE(buildLayout("vet-detour.json", layout));
    {
        ScriptedParkBuilder builder(gameState(), *context, ScriptedParkBuilder::Mode::attach);
        builder.removeFence({ 8, 23 }, 1).fence({ 8, 23 }, 1, kGateObject);
        ASSERT_TRUE(builder.finish().success);
    }
    tick(1);
    ClearConditions();
    auto* vet = FirstVet();
    ASSERT_NE(vet, nullptr);
    std::vector<Animal*> patients;
    for (auto* animal : EntityList<Animal>())
        patients.push_back(animal);
    ASSERT_EQ(patients.size(), 1u);
    const auto* pen = GetZooState(gameState()).enclosures.get(patients.front()->enclosure);
    ASSERT_NE(pen, nullptr);
    ASSERT_EQ(pen->gates.size(), 2u) << "the pen needs its second gate for this test";
    PatrolOnly(*vet, { 4, 8 }, { 40, 12 });
    ASSERT_FALSE(vet->isLocationInPatrol(TileCoordsXY{ 8, 24 }.toCoordsXY()));
    ASSERT_TRUE(vet->isLocationInPatrol(TileCoordsXY{ 8, 10 }.toCoordsXY()));
    ASSERT_NO_FATAL_FAILURE(dropOn(*vet, { 10, 26 }));
    const auto patientId = patients.front()->id;
    patients.front()->condition = AnimalCondition::ill;

    tickDays(kDaysToTreat);
    const auto* patient = gameState().entities.getEntity<Animal>(patientId);
    ASSERT_NE(patient, nullptr);
    EXPECT_EQ(patient->condition, AnimalCondition::none)
        << "the zebra was still ill after " << kDaysToTreat << " days; the vet is at " << vet->nextLoc.x / kCoordsXYStep
        << "," << vet->nextLoc.y / kCoordsXYStep;
}

// Review fix (M29c): a patient behind gates no vet's patrol holds is nobody's. The vet keeps patrolling (it is never sent
// in, nothing claims the animal) rather than chasing it; before, each such patient also cost every free vet a search of
// the whole path network on every tile it stepped to.
TEST_F(ZooVetRoute, LeavesAPatientNoVetsPatrolCovers)
{
    constexpr uint32_t kDays = 3;
    // A day is 528 ticks (the date advances a month every 16,384 ticks, 31 days to a month).
    constexpr uint32_t kTicksADay = 528;
    ASSERT_NO_FATAL_FAILURE(disableCareRolls());
    ParkLayout layout;
    ASSERT_NO_FATAL_FAILURE(buildLayout("vet-detour.json", layout));
    ClearConditions();
    auto* vet = FirstVet();
    ASSERT_NE(vet, nullptr);
    PatrolOnly(*vet, { 24, 32 }, { 40, 36 });
    ASSERT_NO_FATAL_FAILURE(dropOn(*vet, { 30, 34 }));
    std::vector<Animal*> patients;
    for (auto* animal : EntityList<Animal>())
        patients.push_back(animal);
    ASSERT_EQ(patients.size(), 1u);
    const auto patientId = patients.front()->id;
    patients.front()->condition = AnimalCondition::ill;

    std::vector<TileCoordsXY> visited;
    bool wentIn = false;
    bool claimed = false;
    for (uint32_t day = 0; day < kDays; day++)
    {
        for (uint32_t t = 0; t < kTicksADay; t++)
        {
            tick(1);
            wentIn = wentIn || vet->state == PeepState::tendingEnclosure;
            const auto* patient = gameState().entities.getEntity<Animal>(patientId);
            ASSERT_NE(patient, nullptr);
            claimed = claimed || !patient->carerId.IsNull();
            const TileCoordsXY here{ CoordsXY{ vet->nextLoc } };
            if (std::find(visited.begin(), visited.end(), here) == visited.end())
                visited.push_back(here);
        }
    }
    const auto* patient = gameState().entities.getEntity<Animal>(patientId);
    ASSERT_NE(patient, nullptr);
    EXPECT_FALSE(wentIn) << "the vet went into a pen its patrol does not reach";
    EXPECT_FALSE(claimed);
    EXPECT_EQ(patient->condition, AnimalCondition::ill);
    EXPECT_EQ(vet->state, PeepState::patrolling);
    EXPECT_GT(visited.size(), 3u) << "the vet stood still instead of patrolling";
}

// Review fix (M29c): one vet and more patients than it can treat at once. The patient ill longest is far down the path,
// the other two are near the vet. Sending the vet to the neediest patient first walked it 28 tiles out and 30 back,
// about 58 in all; nearest first is 2 + 6 + 24 = 32, and under overload the walking is what limits treatments (on
// scale-160 at 8x illness, need-first vets treated a third fewer animals and twice as many died).
TEST_F(ZooVetRoute, AnOverloadedVetTreatsTheNearestPatientsFirst)
{
    constexpr TileCoordsXY kStart{ 29, 10 };
    constexpr int32_t kFarPenFrom = 56;
    // The nearest-first walk on the path: to (27,10), then (33,10), then (57,10).
    constexpr uint32_t kNearestFirstWalk = 2 + 6 + 24;
    // Each visit may count the gate tile once more as the vet leaves the pen onto the path.
    constexpr uint32_t kTilesPerVisitLeeway = 2;
    constexpr uint32_t kPatients = 3;
    constexpr uint32_t kMaxDays = 10;
    constexpr uint32_t kTicksADay = 528;
    ASSERT_NO_FATAL_FAILURE(disableCareRolls());
    ParkLayout layout;
    ASSERT_NO_FATAL_FAILURE(buildLayout("vet-overload.json", layout));
    ClearConditions();
    auto* vet = FirstVet();
    ASSERT_NE(vet, nullptr);
    ASSERT_NO_FATAL_FAILURE(dropOn(*vet, kStart));
    std::vector<EntityId> patients;
    for (auto* animal : EntityList<Animal>())
    {
        animal->condition = AnimalCondition::ill;
        // The far patient has been ill longest: first in need.
        animal->conditionDays = TileCoordsXY{ CoordsXY{ animal->x, animal->y } }.x >= kFarPenFrom ? 10 : 0;
        patients.push_back(animal->id);
    }
    ASSERT_EQ(patients.size(), kPatients);

    const auto untreated = [&] {
        return std::count_if(patients.begin(), patients.end(), [&](EntityId id) {
            const auto* animal = gameState().entities.getEntity<Animal>(id);
            return animal != nullptr && animal->condition != AnimalCondition::none;
        });
    };
    uint32_t walked = 0;
    TileCoordsXY last{ CoordsXY{ vet->nextLoc } };
    for (uint32_t t = 0; t < kMaxDays * kTicksADay && untreated() > 0; t++)
    {
        tick(1);
        const TileCoordsXY here{ CoordsXY{ vet->nextLoc } };
        if (here != last && vet->state == PeepState::patrolling)
            walked++;
        last = here;
    }
    ASSERT_EQ(untreated(), 0) << "not every patient was treated in " << kMaxDays << " days";
    EXPECT_LE(walked, kNearestFirstWalk + kPatients * kTilesPerVisitLeeway)
        << "the vet walked " << walked << " path tiles to treat " << kPatients << " patients";
}

// Review fix (M29c): nearest first, but not to the death. Illness takes health away until the animal dies at 0, so an ill
// animal at half health is urgent and is treated before nearer patients that can wait (on scale-160 at 8x illness, plain
// nearest-first left far patients untreated until they died).
TEST_F(ZooVetRoute, AnUrgentPatientIsTreatedBeforeNearerOnes)
{
    constexpr TileCoordsXY kStart{ 29, 10 };
    constexpr int32_t kFarPenFrom = 56;
    constexpr uint8_t kHalfHealth = 128;
    constexpr uint8_t kFullHealth = 255;
    constexpr uint32_t kMaxDays = 10;
    constexpr uint32_t kTicksADay = 528;
    ASSERT_NO_FATAL_FAILURE(disableCareRolls());
    ParkLayout layout;
    ASSERT_NO_FATAL_FAILURE(buildLayout("vet-overload.json", layout));
    ClearConditions();
    auto* vet = FirstVet();
    ASSERT_NE(vet, nullptr);
    ASSERT_NO_FATAL_FAILURE(dropOn(*vet, kStart));
    std::vector<EntityId> patients;
    EntityId urgent = EntityId::GetNull();
    for (auto* animal : EntityList<Animal>())
    {
        const bool far = TileCoordsXY{ CoordsXY{ animal->x, animal->y } }.x >= kFarPenFrom;
        animal->condition = AnimalCondition::ill;
        animal->conditionDays = 0;
        animal->health = far ? kHalfHealth : kFullHealth;
        if (far)
            urgent = animal->id;
        patients.push_back(animal->id);
    }
    ASSERT_FALSE(urgent.IsNull());

    std::optional<EntityId> firstTreated;
    for (uint32_t t = 0; t < kMaxDays * kTicksADay && !firstTreated.has_value(); t++)
    {
        tick(1);
        for (const auto id : patients)
        {
            const auto* animal = gameState().entities.getEntity<Animal>(id);
            ASSERT_NE(animal, nullptr) << "a patient died before any was treated";
            if (animal->condition == AnimalCondition::none)
                firstTreated = id;
        }
    }
    ASSERT_TRUE(firstTreated.has_value()) << "no patient was treated in " << kMaxDays << " days";
    EXPECT_EQ(*firstTreated, urgent) << "the vet treated a nearer patient before the one at half health";
}

// Review fix (M29c): the vets' routing costs about one search of the path network a tick, however many vets walk it. Ten
// vets patrol a loop; the one patient is behind a gate on a path stub none of them can reach. Before, every vet's step
// onto a new tile re-ran the whole assignment, and each vet's search covered the loop, so one tick could visit the network
// ten times over.
TEST_F(ZooVetRoute, TenWalkingVetsAndAnUnreachablePatientCostAboutOneNetworkSearchATick)
{
    constexpr size_t kVets = 10;
    constexpr uint32_t kTicks = 2 * 528;
    // One search of the network a tick for the assignment, and the vets' own short routes on top.
    constexpr uint64_t kNetworkSearchesATick = 2;
    ASSERT_NO_FATAL_FAILURE(disableCareRolls());
    ParkLayout layout;
    ASSERT_NO_FATAL_FAILURE(buildLayout("vet-unreachable.json", layout));
    ClearConditions();
    size_t vets = 0;
    for (const auto* staff : EntityList<Staff>())
        vets += staff->assignedStaffType == StaffType::vet ? 1 : 0;
    ASSERT_EQ(vets, kVets);

    const TileCoordsXY loopTile{ 4, 10 };
    const auto loopZ = LowestPathHeight(loopTile);
    ASSERT_TRUE(loopZ.has_value());
    const auto beforeNetwork = FootpathRoute::NodesVisited();
    (void)FootpathRoute::Search(
        { { loopTile.x, loopTile.y, *loopZ } }, [](const FootpathRoute::Reached&) { return false; },
        FootpathRoute::StaffStepsFrom);
    const auto network = FootpathRoute::NodesVisited() - beforeNetwork;
    ASSERT_GT(network, 0u);

    std::vector<Animal*> animals;
    for (auto* animal : EntityList<Animal>())
        animals.push_back(animal);
    ASSERT_EQ(animals.size(), 1u);
    animals.front()->condition = AnimalCondition::ill;

    uint64_t worstTick = 0;
    uint32_t ticksThatSearched = 0;
    for (uint32_t t = 0; t < kTicks; t++)
    {
        const auto before = FootpathRoute::NodesVisited();
        tick(1);
        const auto visited = FootpathRoute::NodesVisited() - before;
        worstTick = std::max(worstTick, visited);
        ticksThatSearched += visited > 0 ? 1 : 0;
    }
    EXPECT_GT(ticksThatSearched, 0u) << "the vets never looked for the patient";
    EXPECT_LE(worstTick, kNetworkSearchesATick * network)
        << "one tick visited " << worstTick << " nodes; the network has " << network;
}

// Keepers walked with the same pathfinder (PenVisit::HeadToward) and fell into the same trap: in the vet-detour fixture a
// keeper dropped in the grid under the pen circled it and never reached the gate to clean (20 days, three piles left).
TEST_F(ZooKeeperRoute, CleansAPenWhoseGateIsBehindARowOfPens)
{
    // The 98-step walk took 4,250 ticks (8 days at 528 ticks a day, as for the vet above), and cleaning the three piles, a
    // few tiles apart inside the pen, about 1,150 more: about 10.3 days. 12 leaves a day and a half for a feed on the way.
    constexpr uint32_t kDaysToClean = 12;
    ASSERT_NO_FATAL_FAILURE(disableCareRolls());
    ParkLayout layout;
    ASSERT_NO_FATAL_FAILURE(buildLayout("vet-detour.json", layout));
    ClearConditions();
    auto* vet = FirstVet();
    ASSERT_NE(vet, nullptr);
    vet->pickup();
    auto* keeper = hireKeeper();
    ASSERT_NE(keeper, nullptr);
    tick(1);
    ASSERT_NO_FATAL_FAILURE(dropOn(*keeper, { 8, 24 }));
    std::vector<EntityId> piles;
    for (const TileCoordsXY tile : { TileCoordsXY{ 6, 14 }, TileCoordsXY{ 9, 17 }, TileCoordsXY{ 10, 20 } })
    {
        const auto centre = tile.toCoordsXY().toTileCentre();
        auto* dung = Dung::create(gameState(), { centre, TileElementHeight(centre) }, 0, 0);
        ASSERT_NE(dung, nullptr);
        piles.push_back(dung->id);
    }

    tickDays(kDaysToClean);
    for (const auto id : piles)
        EXPECT_EQ(gameState().entities.getEntity<Dung>(id), nullptr)
            << "pile " << id.ToUnderlying() << " still in the pen after " << kDaysToClean << " days; the keeper is at "
            << keeper->nextLoc.x / kCoordsXYStep << "," << keeper->nextLoc.y / kCoordsXYStep;
}
