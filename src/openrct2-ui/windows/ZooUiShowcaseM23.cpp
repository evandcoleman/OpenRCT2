/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M23b paid-encounter tour: start the game on the m10 base park (m1-control, see BUILD.md) with
 * ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=m23, in RCT2 mode (D-3226). It
 *  - removes every guest and closes the park, then builds a steel-fenced zebra pen beside a footpath, with a gate and
 *    an encounter kiosk on the path side, a trough and two zebras; turns money on if the park had none;
 *  - spawns four willing guests (cash, happiness) on the kiosk's path tile and starts each one viewing through the
 *    game's own GuestTryViewAttraction, so they walk to the edge, view, and join the line; then hires a keeper on the
 *    path. From then on the game runs one tick per tour tick (paused, stepped by gameStateUpdateLogic), so every tick
 *    is traced;
 *  - scripts the legs, each waiting for the sim state that ends it: (a) the queue forms, (b) the keeper arrives,
 *    (c) the zebra comes to the hatch, (d) the front guest pays (the money effect) and feeds, (e) the queue moves up and
 *    the served guest leaves; then all four sessions run out. Then (f) the finances window with the "Animal encounters"
 *    row filled and the served guest's window on its thoughts page;
 *  - at the first session's start, with the game paused, saves the scene at camera rotations 0 to 3 and zooms 0 to 2
 *    (`m23-session-r<R>-z<Z>.png`) and checks the paint order of everyone standing at the hatch in each rotation, per
 *    32 px paint column as the viewport sorts: a guest or keeper on the path tile is drawn after the hatch when the
 *    path side faces the camera and before it otherwise, and the serving animal the other way round;
 *  - records every game tick of the four guests, the keeper and every serving animal with the M23a recorder
 *    (zoo/harness/EncounterTrace.h) and writes m23.json, plus frames every kFrameEvery ticks at zoom 0 in frames/.
 * It exits 2 on any violation: a trace invariant, a sort-order miss, a leg that never ends, no money effect when the
 * guest pays, an empty finances row or a missing thought.
 */

#include "../UiStringIds.h"
#include "Windows.h"
#include "ZooUiShowcaseTour.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <limits>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/PaletteMap.h>
#include <openrct2/drawing/SpriteAudit.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/entity/MoneyEffect.h>
#include <openrct2/entity/Peep.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Finance.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/paint/Paint.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/world/tile_element/WallElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/encounter/EncounterQueue.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/enclosure/EnclosureRegistry.h>
#include <openrct2/zoo/harness/EncounterTrace.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/welfare/Habitat.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 20;
        constexpr uint32_t kViewSettleTicks = 40;
        constexpr uint8_t kRotations = 4;
        constexpr std::array<int8_t, 3> kZooms = { 0, 1, 2 };
        constexpr uint32_t kFrameEvery = 8;      // a frame at zoom 0 every this many game ticks while a leg runs
        constexpr uint32_t kQueueTicks = 1500;   // the four guests walk to the edge, view and line up
        constexpr uint32_t kKeeperTicks = 3000;  // the keeper walks from the path's end and starts hosting
        constexpr uint32_t kAnimalTicks = 2000;  // the zebra walks to the hatch (the session gives up at 1024)
        constexpr uint32_t kSessionTicks = 600;  // a session is 384 ticks
        constexpr uint32_t kMoveUpTicks = 600;   // the next guest steps up and the served one walks off
        constexpr uint32_t kAllServedTicks = 9000;
        constexpr uint8_t kGuests = 4;
        constexpr uint8_t kStandTicks = 6;       // a scripted guest's view ends this soon after it stands (as the fixture)
        constexpr money64 kRichCash = 1000;      // £100
        constexpr uint8_t kHappy = 200;
        constexpr money64 kParkCash = 1000000;
        constexpr uint16_t kFood = 1000;
        constexpr int32_t kLeaveDistance = 40;   // a served guest has left the line once this far from the kiosk tile

        constexpr std::string_view kSteel = "zoo.wall.fence_steel";
        constexpr std::string_view kHatch = "zoo.wall.encounter_kiosk";
        constexpr std::string_view kZebra = "zoo.animal.zebra";
        constexpr std::string_view kTrough = "zoo.scenery_small.water_trough";

        // The m1 parks own every tile but the spawn's; their path loop and pen fill x 10..16, y 13..19. The encounter pen
        // is south of a footpath along y = 20 (edges: 0 is -x, 1 is +y, 2 is +x, 3 is -y); the hatch and the gate are
        // on the pen's north edge, toward the path, as in ZooEncounterFixture.
        constexpr int32_t kPathY = 20;
        constexpr TileCoordsXY kPathFrom{ 18, kPathY };
        constexpr TileCoordsXY kPathTo{ 27, kPathY };
        constexpr TileCoordsXY kPenMin{ 19, 21 };
        constexpr TileCoordsXY kPenMax{ 24, 25 };
        constexpr Direction kTowardPath = 3;
        constexpr TileCoordsXY kHatchTile{ 21, kPenMin.y };
        constexpr TileCoordsXY kGateTile{ 23, kPenMin.y };
        constexpr TileCoordsXY kTroughTile{ 19, 25 };
        constexpr std::array<TileCoordsXY, 2> kZebraTiles = { { { 21, 23 }, { 22, 23 } } };
        constexpr TileCoordsXY kKeeperStart{ 26, kPathY }; // east of the gate: the keeper walks past it to the kiosk
        constexpr TileCoordsXY kViewCentre{ kHatchTile.x, kHatchTile.y };

        class M23Tour final : public ITour
        {
        public:
            explicit M23Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                std::filesystem::create_directories(_outDir / "frames");
                _steps.push_back([this] { clearGuests(); });
                _steps.push_back([this] { build(); });
                _steps.push_back([this] { view(0, 0); });
                _steps.push_back([this] { still("m23-pen.png"); });
                _steps.push_back([this] { spawnGuests(); });
                _steps.push_back([this] { leg("queue-forms", kQueueTicks, [this] { return queueFormed(); }); });
                _steps.push_back([this] { still("m23-queue.png"); });
                _steps.push_back([this] { hireKeeper(); });
                _steps.push_back([this] { leg("keeper-arrives", kKeeperTicks, [this] { return keeperHosting(); }); });
                _steps.push_back([this] { still("m23-keeper.png"); });
                _steps.push_back([this] { leg("zebra-to-hatch", kAnimalTicks, [this] { return sessionRunning(); }); });
                _steps.push_back([this] { checkPaid(); });
                _steps.push_back([this] { still("m23-pay.png"); });
                _steps.push_back([this] { gallery(); });
                _steps.push_back([this] { leg("feeding", kSessionTicks / 2, [this] { return halfwayFed(); }); });
                _steps.push_back([this] { still("m23-feeding.png"); });
                _steps.push_back([this] { leg("session-ends", kSessionTicks, [this] { return firstServed(); }); });
                _steps.push_back([this] { leg("queue-moves-up", kMoveUpTicks, [this] { return movedUp(); }); });
                _steps.push_back([this] { still("m23-moved-up.png"); });
                _steps.push_back([this] { leg("all-served", kAllServedTicks, [this] { return allServed(); }); });
                _steps.push_back([this] { still("m23-all-served.png"); });
                _steps.push_back([this] { openFinances(); });
                _steps.push_back([this] { captureWindow(WindowClass::finances, "m23-finances.png"); });
                _steps.push_back([this] { openThoughts(); });
                _steps.push_back([this] { captureWindow(WindowClass::peep, "m23-guest-thought.png"); });
                _steps.push_back([this] { finish(); });
            }

            void tick() override
            {
                if (_wait > 0)
                {
                    _wait--;
                    return;
                }
                if (_active)
                {
                    if (_active())
                        _active = nullptr;
                    return;
                }
                if (_next < _steps.size())
                {
                    // a step may insert steps; run a copy so the vector can grow under it
                    const auto run = _steps[_next++];
                    run();
                }
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            std::function<bool()> _active;
            size_t _next{};
            uint32_t _wait{ 60 };
            std::vector<std::string> _violations;
            std::vector<std::string> _staged;
            json_t _stills = json_t::array();
            json_t _legs = json_t::array();
            json_t _sort = json_t::array();
            std::optional<Zoo::EncounterKiosk> _kiosk;
            std::vector<EntityId> _guests;
            EntityId _keeper = EntityId::GetNull();
            EntityId _served = EntityId::GetNull();
            EntityId _secondInLine = EntityId::GetNull();
            std::optional<Zoo::EncounterTraceRecorder> _recorder;
            uint32_t _frames{};

            // ---- staging --------------------------------------------------------------------------------------------

            void settle(uint32_t ticks = kSettleTicks)
            {
                Drawing::GfxInvalidateScreen();
                _wait = ticks;
            }

            void violation(const std::string& step, const std::string& text)
            {
                _violations.push_back(step + ": " + text);
                Log("VIOLATION " + step + ": " + text);
            }

            void stage(const std::string& what)
            {
                _staged.push_back(what);
                Log("staged " + what);
            }

            static void SetPaused(bool paused)
            {
                if (paused)
                    gGamePaused |= GAME_PAUSED_NORMAL;
                else
                    gGamePaused &= static_cast<uint8_t>(~GAME_PAUSED_NORMAL);
            }

            void clearGuests()
            {
                std::vector<Guest*> guests;
                for (auto* g : EntityList<Guest>())
                    guests.push_back(g);
                for (auto* g : guests)
                    PeepEntityRemove(g);
                getGameState().park.flags.unset(ParkFlag::parkOpen);
                stage("removed " + std::to_string(guests.size()) + " guests and closed the park");
                settle();
            }

            // The pen as a player would build it (no charge, research ignored), as ZooEncounterFixture builds it: the
            // path first, since the hatch needs a footpath beside it (D-3303).
            void build()
            {
                auto& gameState = getGameState();
                const bool hadNoMoney = gameState.park.flags.has(ParkFlag::noMoney);
                gameState.park.flags.set(ParkFlag::noMoney);
                gameState.cheats.ignoreResearchStatus = true;
                Zoo::ScriptedParkBuilder builder(gameState, *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                builder.pathLine(kPathFrom, kPathTo);
                builder.fenceRect(kPenMin, kPenMax, kSteel).removeFence(kGateTile, kTowardPath);
                builder.removeFence(kHatchTile, kTowardPath).fence(kHatchTile, kTowardPath, kHatch);
                builder.fence(kGateTile, kTowardPath, Zoo::kGateObject);
                builder.scenery(kTroughTile, kTrough);
                for (const auto& tile : kZebraTiles)
                    builder.animal(tile, kZebra);
                const auto result = builder.finish();
                gameState.cheats.ignoreResearchStatus = false;
                // Encounters are paid: the park keeps money whatever the base park had.
                gameState.park.flags.unset(ParkFlag::noMoney);
                gameState.park.cash = std::max(gameState.park.cash, kParkCash);
                if (!result.success)
                {
                    violation("build", result.error);
                    finish();
                    return;
                }
                stage(std::string("a steel zebra pen with a gate, an encounter kiosk, a trough and two zebras; money ")
                      + (hadNoMoney ? "turned on" : "was on"));
                _steps.insert(_steps.begin() + static_cast<std::ptrdiff_t>(_next), [this] { findKiosk(); });
                settle();
            }

            // The kiosk the sim found on the pen (the first zoo tick after the build scans the habitats).
            void findKiosk()
            {
                auto& zoo = Zoo::GetZooState(getGameState());
                for (const auto& habitat : zoo.habitats)
                {
                    if (habitat.kiosks.empty())
                        continue;
                    _kiosk = habitat.kiosks.front();
                    zoo.enclosures.addFood(habitat.id, kFood);
                }
                if (!_kiosk)
                {
                    violation("build", "the sim found no encounter kiosk on the pen");
                    finish();
                    return;
                }
                stage("kiosk at path tile " + std::to_string(_kiosk->pathTile.x) + "," + std::to_string(_kiosk->pathTile.y));
            }

            // Four willing guests on the kiosk's path tile, each started viewing by the game's own view attempt.
            void spawnGuests()
            {
                auto& attractions = GetContext()->GetSimModules().attractions();
                attractions.setViewAttemptChance(Sim::AttractionRegistry::kViewAttemptAlways);
                const auto tile = _kiosk->pathTile;
                const auto centre = CoordsXYZ{ tile.toCoordsXY() + CoordsXY{ 16, 16 }, tile.toCoordsXYZ().z };
                for (uint8_t i = 0; i < kGuests; i++)
                {
                    auto* guest = Guest::generate(centre);
                    if (guest == nullptr)
                    {
                        violation("spawn", "Guest::generate failed");
                        continue;
                    }
                    guest->outsideOfPark = false;
                    if (const auto placed = guest->place(tile, true); placed.error != GameActions::Status::ok)
                        violation("spawn", "a guest could not be placed on the kiosk tile: " + placed.getErrorMessage());
                    guest->nextLoc = tile.toCoordsXYZ(); // the tile the view attempt reads (as the fixture sets it)
                    guest->cashInPocket = kRichCash;
                    guest->happiness = kHappy;
                    guest->happinessTarget = kHappy;
                    if (!GuestTryViewAttraction(*guest))
                        violation("spawn", "guest " + std::to_string(i) + " did not start viewing at the kiosk");
                    _guests.push_back(guest->id);
                }
                SetPaused(true);
                _recorder.emplace(getGameState(), *_kiosk, _guests, _keeper);
                stage("4 guests with £100 and happiness 200 viewing at the kiosk's edge; the game now steps one tick per "
                      "tour tick");
            }

            void hireKeeper()
            {
                GameActions::StaffHireNewAction action(false, StaffType::zookeeper, kObjectEntryIndexNull, 0);
                // run now, as the game tick would, even though the tour has the game paused (ZooEncounterFixture does the same)
                gInUpdateCode = true;
                auto result = GameActions::Execute(&action, getGameState());
                gInUpdateCode = false;
                if (result.error != GameActions::Status::ok)
                {
                    violation("keeper", "hire failed: " + result.getErrorMessage());
                    finish();
                    return;
                }
                _keeper = result.getData<GameActions::StaffHireNewActionResult>().StaffEntityId;
                auto* keeper = getGameState().entities.tryGetEntity<Staff>(_keeper);
                const auto at = TileCoordsXYZ(CoordsXYZ{ kKeeperStart.toCoordsXY(), TileElementHeight(kKeeperStart.toCoordsXY()) });
                if (keeper == nullptr)
                    violation("keeper", "the hired keeper does not exist");
                else if (const auto placed = keeper->place(at, true); placed.error != GameActions::Status::ok)
                    violation("keeper", "could not place the keeper on the path: " + placed.getErrorMessage());
                _recorder.emplace(getGameState(), *_kiosk, _guests, _keeper);
                stage("hired a keeper on the path east of the gate");
            }

            // ---- legs: one game tick per tour tick, traced -------------------------------------------------------

            void leg(const std::string& name, uint32_t limit, std::function<bool()> done)
            {
                const auto start = getGameState().currentTicks;
                _active = [this, name, limit, done, start, ticks = uint32_t{}]() mutable {
                    if (done())
                    {
                        _legs.push_back({ { "leg", name }, { "ticks", ticks }, { "from", start } });
                        Log("leg " + name + " done after " + std::to_string(ticks) + " ticks");
                        return true;
                    }
                    if (ticks++ >= limit)
                    {
                        violation(name, "did not end within " + std::to_string(limit) + " ticks");
                        _next = _steps.size() - 1; // straight to finish
                        return true;
                    }
                    step();
                    return false;
                };
            }

            void step()
            {
                gameStateUpdateLogic();
                const auto now = getGameState().currentTicks;
                if (_recorder)
                    _recorder->record(now);
                if (now % kFrameEvery == 0)
                {
                    char name[32];
                    std::snprintf(name, sizeof(name), "frames/m23-%05u.png", _frames++);
                    SaveScreenshot(_outDir, name);
                }
            }

            const Zoo::KioskRecord* record() const
            {
                return _kiosk ? Zoo::FindRecord(Zoo::GetZooState(getGameState()).encounters, _kiosk->key) : nullptr;
            }

            Guest* guest(EntityId id) const
            {
                return id.IsNull() ? nullptr : getGameState().entities.tryGetEntity<Guest>(id);
            }

            bool queueFormed()
            {
                const auto* r = record();
                if (r == nullptr || r->queue.size() != kGuests)
                {
                    // shorten each scripted view once the guest stands, as the fixture does
                    for (auto id : _guests)
                    {
                        auto* g = guest(id);
                        if (g != nullptr && g->state == PeepState::watching && g->subState == 1 && g->timeToStand > kStandTicks
                            && !Zoo::IsQueued(Zoo::GetZooState(getGameState()).encounters, id))
                            g->timeToStand = kStandTicks;
                    }
                    return false;
                }
                return std::all_of(r->queue.begin(), r->queue.end(), [this](EntityId id) {
                    const auto* g = guest(id);
                    return g != nullptr && g->state == PeepState::watching && g->subState == 1;
                });
            }

            bool keeperHosting() const
            {
                const auto* r = record();
                const auto* keeper = getGameState().entities.tryGetEntity<Staff>(_keeper);
                return r != nullptr && r->host == _keeper && keeper != nullptr && keeper->state == PeepState::hostingEncounter
                    && r->phase != Zoo::EncounterPhase::idle;
            }

            bool sessionRunning()
            {
                const auto* r = record();
                if (r == nullptr || r->phase != Zoo::EncounterPhase::inSession)
                    return false;
                _served = r->queue.empty() ? EntityId::GetNull() : r->queue.front();
                _secondInLine = r->queue.size() > 1 ? r->queue[1] : EntityId::GetNull();
                return true;
            }

            bool halfwayFed() const
            {
                const auto* r = record();
                return r == nullptr || r->phase != Zoo::EncounterPhase::inSession || r->phaseTicks >= 192;
            }

            bool firstServed() const
            {
                return Zoo::GetZooState(getGameState()).encounters.totals.sold >= 1;
            }

            // The second guest is at the front and standing at slot 0, and the served guest has walked off.
            bool movedUp() const
            {
                const auto* r = record();
                const auto* next = guest(_secondInLine);
                const auto* served = guest(_served);
                const bool front = r != nullptr && !r->queue.empty() && r->queue.front() == _secondInLine && next != nullptr
                    && next->state == PeepState::watching && next->subState == 1;
                const auto corner = _kiosk->pathTile.toCoordsXY() + CoordsXY{ 16, 16 };
                const bool gone = served == nullptr
                    || (served->state == PeepState::walking
                        && Zoo::StepOf(CoordsXY{ served->x, served->y }, corner) >= kLeaveDistance);
                return front && gone;
            }

            bool allServed() const
            {
                return Zoo::GetZooState(getGameState()).encounters.totals.sold >= kGuests;
            }

            void checkPaid()
            {
                size_t effects = 0;
                for ([[maybe_unused]] auto* effect : EntityList<MoneyEffect>())
                    effects++;
                if (effects == 0)
                    violation("pay", "no money effect when the front guest paid");
                const auto takings = getGameState().park.expenditureTable[0][EnumValue(ExpenditureType::animalEncounters)];
                if (takings <= 0)
                    violation("pay", "the Animal encounters row is empty after the guest paid");
                stage("the front guest paid: " + std::to_string(effects) + " money effect(s), row " + std::to_string(takings));
            }

            // ---- views, stills, the gallery and the sort check ---------------------------------------------------

            void view(uint8_t rotation, int8_t zoom)
            {
                if (auto* main = WindowGetMain(); main != nullptr && main->viewport != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ zoom }, false);
                    for (uint8_t turns = 0; turns < kRotations && main->viewport->rotation != rotation; turns++)
                        ViewportRotateSingle(main, 1);
                    if (main->viewport->rotation != rotation)
                        violation("view", "could not turn the camera to rotation " + std::to_string(rotation));
                    const auto at = kViewCentre.toCoordsXY() + CoordsXY{ 16, 0 };
                    WindowScrollToLocation(*main, { at, TileElementHeight(at) });
                }
                settle(kViewSettleTicks);
            }

            void still(const std::string& file)
            {
                SaveScreenshot(_outDir, file);
                json_t s = { { "file", file }, { "tick", getGameState().currentTicks } };
                if (auto* main = WindowGetMain(); main != nullptr && main->viewport != nullptr)
                {
                    s["rotation"] = main->viewport->rotation;
                    s["zoom"] = static_cast<int>(static_cast<int8_t>(main->viewport->zoom));
                }
                _stills.push_back(std::move(s));
                settle(2);
            }

            // Every rotation at every zoom, the sort check once per rotation; then back to rotation 0, zoom 0.
            void gallery()
            {
                std::vector<std::function<void()>> shots;
                for (uint8_t r = 0; r < kRotations; r++)
                {
                    for (const auto z : kZooms)
                    {
                        shots.push_back([this, r, z] { view(r, z); });
                        shots.push_back([this, r, z] {
                            still("m23-session-r" + std::to_string(r) + "-z" + std::to_string(z) + ".png");
                        });
                    }
                    shots.push_back([this, r] { checkSort(r); });
                }
                shots.push_back([this] { view(0, 0); });
                _steps.insert(_steps.begin() + static_cast<std::ptrdiff_t>(_next), shots.begin(), shots.end());
            }

            WallElement* hatchWall() const
            {
                auto* element = MapGetFirstElementAt(kHatchTile.toCoordsXY());
                if (element == nullptr)
                    return nullptr;
                do
                {
                    if (auto* wall = element->asWall(); wall != nullptr && wall->getDirection() == kTowardPath)
                        return wall;
                } while (!(element++)->isLastForTile());
                return nullptr;
            }

            // Paint order at the hatch in `rotation`, per 32 px column as ViewportPaint sorts (Viewport.cpp): everyone on
            // the path side is drawn after the hatch when that side faces the camera, before it otherwise; the animal at
            // the spot the other way round. Order only shows where the two draw the same pixel, so a column where they are
            // the wrong way round is a violation only when the hatch's pixels cover some of theirs there (D-3353).
            // The pixels one paint struct (and what is attached to it) covers in the column, drawn alone in software
            // (GfxDrawSprite goes to the drawing engine, not to these bits).
            static std::vector<bool> drawnMask(Drawing::RenderTarget& rt, std::vector<uint8_t>& bits, const PaintStruct& ps)
            {
                std::fill(bits.begin(), bits.end(), 0);
                GfxDrawSpritePaletteSetSoftware(rt, ps.image_id, ps.ScreenPos, Drawing::PaletteMap::GetDefault());
                for (const auto* attached = ps.Attached; attached != nullptr; attached = attached->NextEntry)
                    GfxDrawSpritePaletteSetSoftware(rt, attached->image_id, ps.ScreenPos + attached->RelativePos, Drawing::PaletteMap::GetDefault());
                std::vector<bool> mask(bits.size());
                std::transform(bits.begin(), bits.end(), mask.begin(), [](uint8_t b) { return b != 0; });
                return mask;
            }

            void checkSort(uint8_t rotation)
            {
                const auto* wall = hatchWall();
                if (wall == nullptr)
                {
                    violation("sort", "no hatch wall on the pen's north edge");
                    return;
                }
                const auto penCentre = CoordsXYZ{ kHatchTile.toCoordsXY() + CoordsXY{ 16, 16 }, wall->getBaseZ() };
                const auto pathCentre = CoordsXYZ{ _kiosk->pathTile.toCoordsXY() + CoordsXY{ 16, 16 }, wall->getBaseZ() };
                const bool pathNear = Translate3DTo2DWithZ(rotation, pathCentre).y > Translate3DTo2DWithZ(rotation, penCentre).y;

                struct Watched
                {
                    std::string who;
                    const EntityBase* entity;
                    bool afterWall;
                };
                std::vector<Watched> watched;
                if (const auto* r = record())
                {
                    for (size_t i = 0; i < r->queue.size(); i++)
                        if (const auto* g = guest(r->queue[i]))
                            watched.push_back({ "guest in slot " + std::to_string(i), g, pathNear });
                    if (const auto* keeper = getGameState().entities.tryGetEntity<Staff>(r->host))
                        watched.push_back({ "keeper", keeper, pathNear });
                    if (const auto* animal = getGameState().entities.tryGetEntity<Zoo::Animal>(r->animal))
                        watched.push_back({ "serving zebra", animal, !pathNear });
                }
                if (watched.size() < 3)
                    violation("sort", "fewer than three people at the hatch in rotation " + std::to_string(rotation));

                const auto centre = Translate3DTo2DWithZ(rotation, CoordsXYZ{ penCentre.x, penCentre.y, penCentre.z });
                constexpr int32_t kHalf = 128;
                constexpr int32_t kColumn = kCoordsXYStep;
                constexpr int32_t kHeight = 2 * kHalf;
                std::vector<uint8_t> bits(static_cast<size_t>(kColumn * kHeight));
                size_t compared = 0;
                const auto left = centre.x - kHalf;
                const auto firstColumn = (left >= 0 ? left : left - kColumn + 1) / kColumn * kColumn;
                for (int32_t x = firstColumn; x < centre.x + kHalf; x += kColumn)
                {
                    Drawing::RenderTarget rt{};
                    rt.bits = reinterpret_cast<Drawing::PaletteIndex*>(bits.data());
                    rt.x = x;
                    rt.y = centre.y - kHalf;
                    rt.width = kColumn;
                    rt.height = kHeight;
                    rt.zoom_level = ZoomLevel{ 0 };
                    constexpr int32_t cullingY = ZoomLevel::max().ApplyInversedTo(std::numeric_limits<int32_t>::max()) / 2;
                    rt.cullingX = x;
                    rt.cullingY = -cullingY;
                    rt.cullingWidth = kColumn;
                    rt.cullingHeight = cullingY * 2;
                    auto* main = WindowGetMain();
                    PaintSession* session = PaintSessionAlloc(rt, main->viewport->flags, rotation);
                    PaintSessionGenerate(*session);
                    PaintSessionArrange(*session);
                    std::optional<size_t> wallAt;
                    const PaintStruct* wallPs = nullptr;
                    std::vector<std::optional<size_t>> at(watched.size());
                    std::vector<const PaintStruct*> entityPs(watched.size());
                    size_t index = 0;
                    for (PaintStruct* ps = session->PaintHead; ps != nullptr; ps = ps->NextQuadrantEntry, index++)
                    {
                        if (ps->InteractionItem == ViewportInteractionItem::wall && static_cast<const void*>(ps->Element) == static_cast<const void*>(wall) && !wallAt)
                        {
                            wallAt = index;
                            wallPs = ps;
                        }
                        for (size_t i = 0; i < watched.size(); i++)
                            // a tile's paint struct keeps the last entity drawn (CurrentlyDrawnEntity), so match the kind too
                            if (ps->InteractionItem == ViewportInteractionItem::entity && ps->Entity == watched[i].entity && !at[i])
                            {
                                at[i] = index;
                                entityPs[i] = ps;
                            }
                    }
                    if (wallAt)
                    {
                        const auto wallMask = drawnMask(rt, bits, *wallPs);
                        for (size_t i = 0; i < watched.size(); i++)
                        {
                            if (!at[i])
                                continue;
                            compared++;
                            const bool after = *at[i] > *wallAt;
                            const auto mask = drawnMask(rt, bits, *entityPs[i]);
                            size_t shared = 0;
                            for (size_t p = 0; p < mask.size(); p++)
                                shared += mask[p] && wallMask[p] ? 1 : 0;
                            const auto count = [](const std::vector<bool>& m) { return std::count(m.begin(), m.end(), true); };
                            _sort.push_back({ { "rotation", rotation }, { "column", x }, { "who", watched[i].who },
                                              { "afterHatch", after }, { "expected", watched[i].afterWall },
                                              { "sharedPixels", shared }, { "hatchPixels", count(wallMask) },
                                              { "theirPixels", count(mask) } });
                            if (after != watched[i].afterWall && shared > 0)
                                violation(
                                    "sort", watched[i].who + " drawn " + (after ? "after" : "before") + " the hatch over "
                                        + std::to_string(shared) + " px in rotation " + std::to_string(rotation)
                                        + ", column " + std::to_string(x));
                        }
                    }
                    PaintSessionFree(session);
                }
                if (compared == 0)
                    violation("sort", "nobody shares a paint column with the hatch in rotation " + std::to_string(rotation));
                stage("sort order at the hatch, rotation " + std::to_string(rotation) + ": " + std::to_string(compared)
                      + " column pairs, path side " + (pathNear ? "near" : "far"));
            }

            // ---- windows -------------------------------------------------------------------------------------------

            void openFinances()
            {
                GetWindowManager()->CloseAll();
                const auto takings = getGameState().park.expenditureTable[0][EnumValue(ExpenditureType::animalEncounters)];
                if (takings <= 0)
                    violation("finances", "the Animal encounters row is empty");
                if (FinancesOpen() == nullptr)
                    violation("finances", "the finances window did not open");
                stage("finances: Animal encounters " + std::to_string(takings));
                settle();
            }

            void openThoughts()
            {
                GetWindowManager()->CloseAll();
                auto* g = guest(_served);
                if (g == nullptr)
                {
                    violation("thought", "the first served guest has gone");
                    return;
                }
                const bool thought = std::any_of(g->thoughts.begin(), g->thoughts.end(), [](const PeepThought& t) {
                    return t.type == PeepThoughtType::animalEncounter;
                });
                if (!thought)
                    violation("thought", "the served guest has no \"I loved meeting the zebras\" thought");
                auto* w = GuestOpen(g);
                if (w == nullptr)
                {
                    violation("thought", "the guest window did not open");
                    return;
                }
                bool pressed = false;
                for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w->widgets.size()) && !pressed; i++)
                {
                    if (w->widgets[i].tooltip == STR_SHOW_GUEST_THOUGHTS_TIP)
                    {
                        w->onMouseUp(i);
                        pressed = true;
                    }
                }
                if (!pressed)
                    violation("thought", "no thoughts tab on the guest window");
                settle();
            }

            void captureWindow(WindowClass cls, const std::string& name)
            {
                auto* w = GetWindowManager()->FindByClass(cls);
                if (w == nullptr)
                    violation(name, "the window closed");
                else
                    LogWindowRect(*w, name);
                still(name);
            }

            // ---- the record ----------------------------------------------------------------------------------------

            static json_t GuestJson(const Zoo::GuestTrace& trace)
            {
                json_t rows = json_t::array();
                for (const auto& s : trace)
                    rows.push_back({ s.tick, s.position.x, s.position.y, s.visible, s.queued, s.meeting, s.standing, s.var37 });
                return rows;
            }

            void finish()
            {
                SetPaused(false);
                json_t traces = json_t::object();
                if (_recorder)
                {
                    for (const auto& v : _recorder->violations())
                        violation("trace", v);
                    json_t guests = json_t::array();
                    for (size_t i = 0; i < _guests.size(); i++)
                        guests.push_back(GuestJson(_recorder->guestTrace(i)));
                    json_t keeper = json_t::array();
                    for (const auto& s : _recorder->keeperTrace())
                        keeper.push_back({ s.tick, s.position.x, s.position.y, s.visible });
                    json_t animals = json_t::array();
                    for (const auto& [id, trace] : _recorder->animalTraces())
                    {
                        json_t rows = json_t::array();
                        for (const auto& s : trace)
                            rows.push_back({ s.tick, s.position.x, s.position.y, s.position.z, s.visible });
                        animals.push_back({ { "id", id.ToUnderlying() }, { "trace", rows } });
                    }
                    traces = { { "columns", { "tick", "x", "y", "visible", "queued", "meeting", "standing", "var37" } },
                               { "guests", guests },
                               { "keeper", keeper },
                               { "animals", animals } };
                    if (_recorder->animalsTraced() == 0)
                        violation("trace", "no serving animal was ever traced");
                }
                const json_t out = { { "legs", _legs },       { "stills", _stills },         { "sort", _sort },
                                     { "staged", _staged },   { "violations", _violations }, { "trace", traces },
                                     { "frames", _frames },   { "sold", Zoo::GetZooState(getGameState()).encounters.totals.sold } };
                std::ofstream(_outDir / "m23.json") << out.dump() << '\n';
                Log("wrote m23.json (" + std::to_string(_violations.size()) + " violations, " + std::to_string(_frames)
                    + " frames)");
                if (!_violations.empty())
                {
                    SpriteAudit::Flush();
                    std::fflush(nullptr);
                    std::_Exit(2);
                }
                Log("done");
                QuitShowcase();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM23Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M23Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
