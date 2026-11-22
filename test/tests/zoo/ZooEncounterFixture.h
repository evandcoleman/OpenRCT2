/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// A scripted encounter park for the M23a flow fixtures (step 11) and the trace invariants after them (step 12): a
// footpath along y = 3 with one or more steel-fenced 6x5 zebra pens below it, each with a gate and an encounter hatch
// (or a plain fence in the hatch's place), a keeper hired on demand, and guests placed watching across a hatch so the
// join goes through the real attraction seam.
//
// To script a full session: buildPens({ { 4, true } }), hireKeeper(kKeeperStart), queueGuests(0, 1) and tick until
// record(0)->phase is EncounterPhase::inSession (about 600 ticks), then until it is idle again (kSessionTicks more).

#include "ZooAnimalFixture.h"

#include <algorithm>
#include <cstdlib>
#include <gtest/gtest.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/actions/scenery/WallPlaceAction.h>
#include <openrct2/actions/scenery/WallRemoveAction.h>
#include <openrct2/drawing/Colour.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/management/Finance.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/encounter/EncounterGuestQueue.h>
#include <openrct2/zoo/encounter/EncounterQueue.h>
#include <openrct2/zoo/encounter/EncounterSession.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/EncounterTrace.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2::ZooTest
{
    constexpr std::string_view kEncounterHatchId = "zoo.wall.encounter_kiosk";
    constexpr std::string_view kEncounterSteelId = "zoo.wall.fence_steel";
    constexpr std::string_view kEncounterZebraId = "zoo.animal.zebra";
    constexpr std::string_view kEncounterGlassId = "zoo.wall.glass";

    constexpr int32_t kPenWest = 4;    // the first pen's west column; pens sit 8 tiles apart
    constexpr int32_t kPenTop = 4;     // the pen row against the path
    constexpr int32_t kPenBottom = 8;
    constexpr int32_t kPenWidth = 5;   // the east column is x0 + 5
    constexpr Direction kEncounterTowardPath = 3; // from a pen tile on the top row to the path at y = 3
    constexpr Direction kEncounterTowardPen = 1;  // from the path tile into the pen: the queue's view edge
    constexpr TileCoordsXY kKeeperStart{ 3, 3 };

    constexpr money64 kEncounterRichCash = 1000;
    constexpr uint8_t kEncounterHappy = 200;
    constexpr uint32_t kEncounterQueueSettleTicks = 80;
    // From the keeper hosting to the first session starting: the zebra's walk to the spot and a few ticks of slack.
    constexpr uint32_t kEncounterArriveTicks = 2000;
    constexpr int32_t kMaxGuestStepPerTick = Zoo::kEncounterMaxGuestStep;
    constexpr int32_t kMaxAnimalStepPerTick = Zoo::kEncounterMaxAnimalStep;
    constexpr int32_t kMaxKeeperStepPerTick = Zoo::kEncounterMaxKeeperStep;

    // A pool pen (poolSteps > 0) is a water exhibit holding `species`: a glass pane on the path side, a 3x3 pool of
    // `poolSteps` land steps on columns west + 1..west + 3 and rows kPenTop + 1..kPenTop + 3, and its animals on the dry
    // east column (west + 4), clear of the hatch's tile and the gate's.
    struct PenSpec
    {
        int32_t west{ kPenWest };
        bool hasHatch{ true };
        std::string_view species{ kEncounterZebraId };
        uint8_t poolSteps{ 0 };
    };

    struct KioskPen
    {
        PenSpec spec;
        Zoo::EnclosureId id = Zoo::EnclosureId::GetNull();
        std::optional<Zoo::EncounterKiosk> kiosk;
        TileCoordsXY hatchTile{};
        TileCoordsXY gateTile{};
    };

    // Per-tick steps of one entity against a ceiling: the "no teleport, always visible" half of the presentation rules.
    class StepWatch
    {
    public:
        StepWatch(std::string name, int32_t maxStep)
            : _name(std::move(name))
            , _maxStep(maxStep)
        {
        }

        void observe(const EntityBase* entity, uint32_t tick)
        {
            if (entity == nullptr || entity->x == kLocationNull)
            {
                _violations.push_back(_name + " hidden or gone at tick " + std::to_string(tick));
                _previous.reset();
                return;
            }
            const auto now = entity->getLocation();
            if (_previous.has_value())
            {
                const auto step = std::abs(now.x - _previous->x) + std::abs(now.y - _previous->y);
                _largest = std::max(_largest, step);
                if (step > _maxStep)
                    _violations.push_back(_name + " moved " + std::to_string(step) + " at tick " + std::to_string(tick));
            }
            _previous = now;
        }

        [[nodiscard]] const std::vector<std::string>& violations() const
        {
            return _violations;
        }

        [[nodiscard]] int32_t largestStep() const
        {
            return _largest;
        }

    private:
        std::string _name;
        int32_t _maxStep;
        std::optional<CoordsXYZ> _previous;
        int32_t _largest{};
        std::vector<std::string> _violations;
    };

    class ZooEncounterFlowFixture : public ZooAnimalFixture
    {
    protected:
        void SetUp() override
        {
            ZooAnimalFixture::SetUp();
            context->GetSimModules().attractions().setViewAttemptChance(Sim::AttractionRegistry::kViewAttemptAlways);
        }

        // A 32x16 park: a footpath along y = 3 and, per spec, a steel-fenced pen below it with a gate and either an
        // encounter hatch or the plain fence on the hatch's edge, holding two zebras. Food is stocked and care is off, so
        // only the encounter flow moves the animals' state.
        void buildPens(std::vector<PenSpec> specs, bool noMoney = false)
        {
            pens.clear();
            Zoo::ScriptedParkBuilder builder(gameState(), *context);
            builder.map(32, 16).flatLand(14).ownAll().pathLine({ 3, 3 }, { 28, 3 });
            for (const auto& spec : specs)
            {
                for (int32_t i = 0; spec.poolSteps > 0 && i < 9; i++)
                    builder.pool({ spec.west + 1 + i % 3, kPenTop + 1 + i / 3 }, spec.poolSteps);
                KioskPen pen;
                pen.spec = spec;
                pen.hatchTile = { spec.west + 2, kPenTop };
                pen.gateTile = { spec.west + 4, kPenTop };
                builder.fenceRect({ spec.west, kPenTop }, { spec.west + kPenWidth, kPenBottom }, kEncounterSteelId)
                    .removeFence(pen.gateTile, kEncounterTowardPath);
                if (spec.hasHatch)
                    builder.removeFence(pen.hatchTile, kEncounterTowardPath).fence(pen.hatchTile, kEncounterTowardPath, kEncounterHatchId);
                builder.fence(pen.gateTile, kEncounterTowardPath, Zoo::kGateObject);
                if (spec.poolSteps > 0)
                {
                    const TileCoordsXY glassTile{ spec.west + 3, kPenTop };
                    builder.removeFence(glassTile, kEncounterTowardPath).fence(glassTile, kEncounterTowardPath, kEncounterGlassId);
                }
                pens.push_back(pen);
            }
            const auto result = builder.finish();
            ASSERT_TRUE(result.success) << result.error;
            loadSpecies();
            zebra = loadSpeciesObject(kEncounterZebraId);
            ASSERT_NE(zebra, kObjectEntryIndexNull);
            for (auto& pen : pens)
            {
                pen.id = encloseAround({ pen.spec.west + 1, kPenTop + 1 });
                ASSERT_FALSE(pen.id.IsNull());
                if (pen.spec.poolSteps == 0)
                {
                    spawnAnimal({ pen.spec.west + 2, kPenTop + 2 }, pen.id, zebra);
                    spawnAnimal({ pen.spec.west + 3, kPenTop + 2 }, pen.id, zebra);
                    continue;
                }
                const auto occupant = loadSpeciesObject(pen.spec.species);
                ASSERT_NE(occupant, kObjectEntryIndexNull);
                spawnAnimal({ pen.spec.west + 4, kPenTop + 2 }, pen.id, occupant);
                spawnAnimal({ pen.spec.west + 4, kPenTop + 3 }, pen.id, occupant);
            }
            if (noMoney)
                gameState().park.flags.set(ParkFlag::noMoney);
            tick(1); // the first zoo tick scans habitats
            for (auto& pen : pens)
            {
                const auto& habitats = Zoo::GetZooState(gameState()).habitats;
                const auto it = std::find_if(habitats.begin(), habitats.end(), [&pen](const auto& h) { return h.id == pen.id; });
                ASSERT_NE(it, habitats.end());
                ASSERT_EQ(it->kiosks.size(), pen.spec.hasHatch ? 1u : 0u);
                if (pen.spec.hasHatch)
                    pen.kiosk = it->kiosks.front();
                zoo().enclosures.addFood(pen.id, 1000);
            }
            auto* module = dynamic_cast<Zoo::ZooModule*>(context->GetSimModules().find(Zoo::ZooModule::kId));
            ASSERT_NE(module, nullptr);
            module->setCareSettings({ .enabled = false });
            for (auto* animal : EntityList<Zoo::Animal>())
                animal->condition = Zoo::AnimalCondition::none;
        }

        Zoo::ZooState& zoo()
        {
            return Zoo::GetZooState(gameState());
        }

        Staff* hireKeeper(const TileCoordsXY& tile)
        {
            GameActions::StaffHireNewAction action(false, StaffType::zookeeper, kObjectEntryIndexNull, 0);
            gInUpdateCode = true;
            auto result = GameActions::Execute(&action, gameState());
            gInUpdateCode = false;
            EXPECT_EQ(result.error, GameActions::Status::ok) << result.getErrorMessage();
            if (result.error != GameActions::Status::ok)
                return nullptr;
            auto* keeper = gameState().entities.tryGetEntity<Staff>(
                result.getData<GameActions::StaffHireNewActionResult>().StaffEntityId);
            EXPECT_NE(keeper, nullptr);
            if (keeper == nullptr)
                return nullptr;
            const auto location = TileCoordsXYZ(CoordsXYZ{ tile.toCoordsXY(), TileElementHeight(tile.toCoordsXY()) });
            EXPECT_EQ(keeper->place(location, true).error, GameActions::Status::ok);
            return keeper;
        }

        // A guest standing across pen `penIndex`'s hatch at watching position `position`, whose view ends soon.
        EntityId placeWatcher(size_t penIndex, uint8_t position, uint8_t standFor = 2)
        {
            const auto& kiosk = *pens[penIndex].kiosk;
            const auto at = tileCentre({ kiosk.pathTile.x, kiosk.pathTile.y });
            auto* guest = Guest::generate(at);
            EXPECT_NE(guest, nullptr);
            if (guest == nullptr)
                return EntityId::GetNull();
            guest->outsideOfPark = false;
            EXPECT_EQ(guest->place(kiosk.pathTile, true).error, GameActions::Status::ok);
            const auto spot = CoordsXY{ kiosk.pathTile.x * 32, kiosk.pathTile.y * 32 }
                + kWatchingPositionOffsets[kEncounterTowardPen | (position << 2)];
            guest->moveTo({ spot.x, spot.y, kiosk.pathTile.toCoordsXYZ().z });
            guest->nextLoc = kiosk.pathTile.toCoordsXYZ();
            guest->setState(PeepState::watching);
            guest->currentRide = RideId::GetNull();
            guest->currentSeat = kSeatFlagAttraction;
            guest->var37 = static_cast<uint8_t>(kEncounterTowardPen | (position << 2));
            guest->subState = 1;
            guest->timeToStand = standFor;
            guest->cashInPocket = kEncounterRichCash;
            guest->happiness = kEncounterHappy;
            guest->happinessTarget = kEncounterHappy;
            guest->setDestination(spot, 3);
            return guest->id;
        }

        // `count` guests joined to pen `penIndex`'s line, in position order.
        std::vector<EntityId> queueGuests(size_t penIndex, uint8_t count)
        {
            std::vector<EntityId> ids;
            for (uint8_t position = 0; position < count; position++)
                ids.push_back(placeWatcher(penIndex, position, static_cast<uint8_t>(2 + 2 * position)));
            tick(kEncounterQueueSettleTicks);
            EXPECT_EQ(queue(penIndex).size(), count);
            return ids;
        }

        const Zoo::KioskRecord* record(size_t penIndex)
        {
            return Zoo::FindRecord(zoo().encounters, pens[penIndex].kiosk->key);
        }

        std::vector<EntityId> queue(size_t penIndex)
        {
            const auto* r = record(penIndex);
            return r == nullptr ? std::vector<EntityId>{} : r->queue;
        }

        Zoo::EncounterPhase phase(size_t penIndex)
        {
            const auto* r = record(penIndex);
            return r == nullptr ? Zoo::EncounterPhase::idle : r->phase;
        }

        Guest& guest(EntityId id)
        {
            return *gameState().entities.getEntity<Guest>(id);
        }

        Staff& keeper(EntityId id)
        {
            return *gameState().entities.getEntity<Staff>(id);
        }

        Zoo::Animal* animalById(EntityId id)
        {
            return gameState().entities.getEntity<Zoo::Animal>(id);
        }

        // Ticks until `done` or `limit` ticks; the ticks it took (limit when it never held).
        template<typename Pred>
        uint32_t until(Pred done, uint32_t limit)
        {
            for (uint32_t i = 0; i < limit; i++)
            {
                if (done())
                    return i;
                tick(1);
            }
            return limit;
        }

        // The month's "Animal encounters" takings (income is positive, as FinancePayment books it).
        money64 encountersRow()
        {
            return gameState().park.expenditureTable[0][EnumValue(ExpenditureType::animalEncounters)];
        }

        // Removes the wall on `edge` of `tile` through the game action, as the player's bulldozer would.
        void removeWall(const TileCoordsXY& tile, Direction edge)
        {
            GameActions::WallRemoveAction action({ tile.toCoordsXY(), TileElementHeight(tile.toCoordsXY()), edge });
            gInUpdateCode = true;
            const auto result = GameActions::Execute(&action, gameState());
            gInUpdateCode = false;
            EXPECT_EQ(result.error, GameActions::Status::ok) << result.getErrorMessage();
        }

        // The hatch comes out and a plain steel fence goes in its place, so the pen stays closed and the kiosk is gone.
        void swapHatchForFence(size_t penIndex)
        {
            const auto& pen = pens[penIndex];
            removeWall(pen.hatchTile, kEncounterTowardPath);
            const auto index = context->GetObjectManager().GetLoadedObjectEntryIndex(kEncounterSteelId);
            GameActions::WallPlaceAction place(
                index, { pen.hatchTile.toCoordsXY(), TileElementHeight(pen.hatchTile.toCoordsXY()) }, kEncounterTowardPath,
                OpenRCT2::Drawing::Colour::black, OpenRCT2::Drawing::Colour::black, OpenRCT2::Drawing::Colour::black);
            gInUpdateCode = true;
            const auto result = GameActions::Execute(&place, gameState());
            gInUpdateCode = false;
            EXPECT_EQ(result.error, GameActions::Status::ok) << result.getErrorMessage();
        }

        // The pen's two zebras.
        std::vector<Zoo::Animal*> animalsOf(const KioskPen& pen)
        {
            std::vector<Zoo::Animal*> list;
            for (auto* animal : EntityList<Zoo::Animal>())
            {
                if (animal->enclosure == pen.id)
                    list.push_back(animal);
            }
            return list;
        }

        std::vector<KioskPen> pens;
        ObjectEntryIndex zebra = kObjectEntryIndexNull;
    };
} // namespace OpenRCT2::ZooTest
