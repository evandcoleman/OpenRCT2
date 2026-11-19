/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M14 gate capture (M14 step 9, D-2404): start the game on the m10 base park (m1-control, see BUILD.md) with
 * ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=m14. It
 *  - removes every guest and closes the park, so no guest can stand in front of the gate;
 *  - builds a 3x3 steel pen on a clear plot with its east-middle panel left open and a path tile outside it, and saves
 *    that edge with no gate at zoom 0 in each of the four camera rotations (`gate-r<N>-background.png`, the reference
 *    the poses are diffed against);
 *  - places a pen gate on that edge and, with the sim paused, saves it shut, half open (level 2, 30 degrees) and
 *    open (90 degrees) in each rotation
 *    (`gate-r<N>-shut.png`, `-half`, `-open`), posed by a tour-only door frame provider for that one gate;
 *  - restores the zoo's own provider, places one animal in the pen's far corner (a pen only exists while something
 *    lives in it, D-102, so it has no gate before) and walks a keeper through the gate, recording the door level, the keeper's
 *    position and whether the keeper is drawn every tick (`crossing`), saving a frame every second tick near the gate
 *    (`crossing/crossing-NN.png`) for gate_check.py --crossing-sheet.
 * <dir>/gate.json holds each still's file, rotation, the gate's screen window and every entity whose screen box overlaps the
 * window (`occluders`), for tools/zoo-art/gate_check.py. The process exits 2 when a step cannot be staged.
 */

#include "ZooUiShowcaseTour.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/SpriteAudit.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/entity/Peep.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/paint/tile_element/Paint.Wall.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/presentation/GateDoor.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 20;
        constexpr uint32_t kViewSettleTicks = 60;
        // The m1 parks own every tile but the spawn's; their path loop and pen fill x 10..16, y 13..19 (as m10).
        constexpr TileCoordsXY kPenMin{ 20, 13 };
        constexpr TileCoordsXY kPenMax{ 22, 15 };
        // The gate: the east panel of the pen's middle row, facing the camera at rotation 0, with a path outside it.
        constexpr TileCoordsXY kGateTile{ kPenMax.x, (kPenMin.y + kPenMax.y) / 2 };
        constexpr uint8_t kGateEdge = 2;
        constexpr TileCoordsXY kPathTile{ kGateTile.x + 1, kGateTile.y };
        constexpr int8_t kZoom = 0;
        // Every camera rotation: the door table and the paint order differ for each (D-2417).
        constexpr uint8_t kRotations = 4;
        // Half the side of the square screen window around the gate's edge centre that gate_check.py crops (zoom 0).
        constexpr int32_t kWindowHalf = 40;
        constexpr uint32_t kPilesStaged = 2;
        constexpr uint32_t kMaxCrossingTicks = 4000;
        constexpr int32_t kCrossingRadius = 24;
        // A crossing frame every few ticks while the keeper is near the gate, for the review sheet.
        constexpr uint32_t kCrossingFrameEveryTicks = 2;
        constexpr uint32_t kMaxCrossingFrames = 48;

        struct Pose
        {
            const char* name;
            uint8_t level;
        };
        constexpr std::array<Pose, 3> kPoses = { {
            { "shut", Zoo::GateDoor::kShut },
            { "half", 2 },
            { "open", Zoo::GateDoor::kOpen },
        } };

        // The tour-only door frame provider (D-2404): the staged gate shows `sStagedFrame`, every other door what the
        // zoo's provider says. Only ever installed between the pose stills.
        std::optional<uint8_t> sStagedFrame;

        std::optional<uint8_t> StagedDoorFrame(const CoordsXY& tile, uint8_t direction)
        {
            if (sStagedFrame.has_value() && tile == kGateTile.toCoordsXY() && direction == kGateEdge)
                return sStagedFrame;
            return Zoo::GateDoor::PaintFrame(tile, direction);
        }

        Staff* GetStaff(EntityId id)
        {
            return id.IsNull() ? nullptr : getGameState().entities.getEntity<Staff>(id);
        }

        void SetPaused(bool paused)
        {
            if (paused)
                gGamePaused |= GAME_PAUSED_NORMAL;
            else
                gGamePaused &= static_cast<uint8_t>(~GAME_PAUSED_NORMAL);
        }

        // A view-space rectangle (an entity's sprite rect) in screen pixels through the main view; nullopt without one.
        std::optional<ScreenRect> ViewToScreen(const ScreenRect& rect)
        {
            auto* main = WindowGetMain();
            if (main == nullptr || main->viewport == nullptr)
                return std::nullopt;
            const auto& vp = *main->viewport;
            const auto convert = [&](const ScreenCoordsXY& p) {
                return vp.pos
                    + ScreenCoordsXY{ vp.zoom.ApplyInversedTo(p.x - vp.viewPos.x),
                                      vp.zoom.ApplyInversedTo(p.y - vp.viewPos.y) };
            };
            return ScreenRect{ convert(rect.point1), convert(rect.point2) };
        }

        json_t WindowJson(const ScreenRect& window)
        {
            return { { "left", window.getLeft() },
                     { "top", window.getTop() },
                     { "right", window.getRight() },
                     { "bottom", window.getBottom() } };
        }

        class M14Tour final : public ITour
        {
        public:
            explicit M14Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                std::error_code ec;
                std::filesystem::create_directories(_outDir / "crossing", ec);
                _steps = {
                    [this] { settle(); },
                    [this] { clearGuests(); },
                    [this] { buildPen(); },
                };
                for (uint8_t rotation = 0; rotation < kRotations; rotation++)
                {
                    _steps.push_back([this, rotation] { viewGate(rotation); });
                    _steps.push_back([this, rotation] { captureStill(rotation, "background"); });
                }
                _steps.push_back([this] { placeGate(); });
                for (uint8_t rotation = 0; rotation < kRotations; rotation++)
                {
                    _steps.push_back([this, rotation] { viewGate(rotation); });
                    for (const auto& pose : kPoses)
                    {
                        _steps.push_back([this, pose] { stagePose(pose); });
                        _steps.push_back([this, rotation, pose] { captureStill(rotation, pose.name); });
                    }
                }
                _steps.push_back([this] { viewGate(0); });
                _steps.push_back([this] { endPoses(); });
                _steps.push_back([this] { placeResident(); });
                _steps.push_back([this] { stageCrossing(); });
                _steps.push_back([this] { traceCrossing(); });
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
                    _steps[_next++]();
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
            json_t _crossing = json_t::array();
            std::optional<Zoo::ViewEdge> _gate;
            EntityId _keeper{ EntityId::GetNull() };
            uint32_t _crossingTicks{};
            uint32_t _crossingFrames{};
            bool _wentIn{};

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

            static CoordsXYZ gateWorld()
            {
                const auto centre = Zoo::GateDoor::EdgeCentre(kGateTile.toCoordsXY(), kGateEdge);
                return { centre, TileElementHeight(centre) };
            }

            // The main view on the gate at zoom 0, turned to camera rotation `rotation`.
            void viewGate(uint8_t rotation)
            {
                if (auto* main = WindowGetMain(); main != nullptr && main->viewport != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ kZoom }, false);
                    for (uint8_t turns = 0; turns < kRotations && main->viewport->rotation != rotation; turns++)
                        ViewportRotateSingle(main, 1);
                    if (main->viewport->rotation != rotation)
                        violation("view", "could not turn the camera to rotation " + std::to_string(rotation));
                    WindowScrollToLocation(*main, gateWorld());
                }
                settle(kViewSettleTicks);
            }

            // Every guest leaves and the park closes, so none comes back while the gate is staged.
            void clearGuests()
            {
                std::vector<Guest*> guests;
                for (auto* guest : EntityList<Guest>())
                    guests.push_back(guest);
                for (auto* guest : guests)
                    PeepEntityRemove(guest);
                getGameState().park.flags.unset(ParkFlag::parkOpen);
                stage("removed " + std::to_string(guests.size()) + " guests and closed the park");
                settle();
            }

            // The pen with its gate edge left open, and the gate's path tile, built as a player would with no money.
            void buildPen()
            {
                auto& flags = getGameState().park.flags;
                const bool hadNoMoney = flags.has(ParkFlag::noMoney);
                flags.set(ParkFlag::noMoney);
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                builder.fenceRect(kPenMin, kPenMax, "zoo.wall.fence_steel")
                    .removeFence(kGateTile, kGateEdge)
                    .pathLine(kPathTile, kPathTile);
                builder.zookeeper();
                const auto result = builder.finish();
                flags.set(ParkFlag::noMoney, hadNoMoney);
                if (!result.success)
                {
                    violation("build", result.error);
                    finish();
                    return;
                }
                stage("a 3x3 steel pen with its gate edge open and a path tile outside");
                pickKeeper();
                parkKeeperAway();
                SetPaused(true);
            }

            void pickKeeper()
            {
                for (auto* staff : EntityList<Staff>())
                {
                    if (staff->assignedStaffType == StaffType::zookeeper)
                    {
                        _keeper = staff->id;
                        return;
                    }
                }
                violation("build", "no zookeeper after the hire");
            }

            // Every staff member stands on the path loop's far corner during the stills, out of the gate's window.
            void parkKeeperAway()
            {
                const auto away = TileCoordsXY{ 10, 13 }.toCoordsXY().toTileCentre();
                for (auto* staff : EntityList<Staff>())
                    staff->moveTo({ away, TileElementHeight(away) });
            }

            void placeGate()
            {
                SetPaused(false);
                auto& flags = getGameState().park.flags;
                const bool hadNoMoney = flags.has(ParkFlag::noMoney);
                flags.set(ParkFlag::noMoney);
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                builder.fence(kGateTile, kGateEdge, Zoo::kGateObject);
                const auto result = builder.finish();
                flags.set(ParkFlag::noMoney, hadNoMoney);
                if (!result.success)
                    violation("gate", result.error);
                stage("pen gate placed");
                SetWallDoorFrameProvider(StagedDoorFrame);
                settle();
            }

            void stagePose(const Pose& pose)
            {
                SetPaused(true);
                parkKeeperAway();
                sStagedFrame = Zoo::GateDoor::AnimationFrame(pose.level);
                stage(std::string("gate posed ") + pose.name + " (frame " + std::to_string(*sStagedFrame) + ")");
                settle(4);
            }

            void captureStill(uint8_t rotation, const std::string& name)
            {
                const auto file = "gate-r" + std::to_string(rotation) + "-" + name + ".png";
                SaveScreenshot(_outDir, file);
                json_t still = { { "pose", name },
                                 { "rotation", rotation },
                                 { "file", file },
                                    { "frame", sStagedFrame.has_value() ? json_t(*sStagedFrame) : json_t(nullptr) },
                                 { "occluders", occluders() } };
                if (const auto window = gateWindow())
                    still["window"] = WindowJson(*window);
                _stills.push_back(std::move(still));
                settle(2);
            }

            void endPoses()
            {
                sStagedFrame.reset();
                SetWallDoorFrameProvider(Zoo::GateDoor::PaintFrame);
                SetPaused(false);
                stage("zoo door frame provider restored");
                settle();
            }

            static std::optional<ScreenRect> gateWindow()
            {
                const auto at = WorldToScreen(gateWorld());
                if (!at.has_value())
                    return std::nullopt;
                return ScreenRect{ *at - ScreenCoordsXY{ kWindowHalf, 2 * kWindowHalf - kWindowHalf / 2 },
                                   *at + ScreenCoordsXY{ kWindowHalf, kWindowHalf / 2 } };
            }

            // Every entity whose screen box overlaps the gate's window.
            static json_t occluders()
            {
                json_t found = json_t::array();
                const auto window = gateWindow();
                if (!window.has_value())
                    return found;
                auto& entities = getGameState().entities;
                for (uint8_t type = 0; type < static_cast<uint8_t>(EntityType::count); type++)
                {
                    for (const auto id : entities.getEntityList(static_cast<EntityType>(type)))
                    {
                        const auto* entity = entities.getEntity(id);
                        if (entity == nullptr || entity->x == kLocationNull)
                            continue;
                        const auto box = ViewToScreen(entity->spriteData.spriteRect);
                        if (!box.has_value() || box->getRight() < window->getLeft() || box->getLeft() > window->getRight()
                            || box->getBottom() < window->getTop() || box->getTop() > window->getBottom())
                            continue;
                        found.push_back({ { "id", id.ToUnderlying() }, { "type", type } });
                    }
                }
                return found;
            }

            // ---- the crossing ----

            // One animal in the corner farthest from the gate, placed only now so it cannot stand in a pose still.
            void placeResident()
            {
                auto& flags = getGameState().park.flags;
                const bool hadNoMoney = flags.has(ParkFlag::noMoney);
                flags.set(ParkFlag::noMoney);
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                builder.animal(kPenMin);
                const auto result = builder.finish();
                flags.set(ParkFlag::noMoney, hadNoMoney);
                if (!result.success)
                    violation("crossing", "placing the pen's resident failed: " + result.error);
                stage("one animal in the pen's far corner");
                settle();
            }

            void stageCrossing()
            {
                for (const auto& enclosure : Zoo::GetZooState(getGameState()).enclosures.all())
                {
                    for (const auto& gate : enclosure.gates)
                    {
                        if (gate.pathTile.x == kPathTile.x && gate.pathTile.y == kPathTile.y)
                            _gate = gate;
                    }
                }
                auto* keeper = GetStaff(_keeper);
                if (!_gate.has_value() || keeper == nullptr)
                {
                    violation("crossing", "the pen has no gate onto the path tile, or there is no keeper");
                    return;
                }
                uint32_t piles = 0;
                for (const TileCoordsXY tile : { TileCoordsXY{ kPenMin.x, kPenMin.y }, TileCoordsXY{ kPenMin.x, kPenMax.y } })
                {
                    const auto centre = tile.toCoordsXY().toTileCentre();
                    const CoordsXYZ at{ centre, TileElementHeight(centre) };
                    if (piles < kPilesStaged && Zoo::Dung::create(getGameState(), at, 0, 0) != nullptr)
                        piles++;
                }
                const auto centre = kPathTile.toCoordsXY().toTileCentre();
                keeper->moveTo({ centre, _gate->pathTile.z * kCoordsZStep });
                Zoo::PenVisit::Start(*keeper, *_gate, Zoo::PenVisit::TaskKind::clean);
                stage("keeper on the gate's path tile with " + std::to_string(piles) + " piles in the pen");
                _crossingTicks = 0;
                _wentIn = false;
            }

            // Every tick while the keeper is near the gate: the door level the painter uses, the keeper's position and
            // whether it is drawn. Ends once the keeper has been in and is back out on the path.
            void traceCrossing()
            {
                if (!_gate.has_value())
                    return;
                _active = [this] {
                    auto* keeper = GetStaff(_keeper);
                    if (keeper == nullptr || ++_crossingTicks > kMaxCrossingTicks)
                    {
                        violation("crossing", "the keeper did not come back out within the tick limit");
                        return true;
                    }
                    const auto at = keeper->getLocation();
                    const auto gate = gateWorld();
                    const double distance = std::hypot(at.x - gate.x, at.y - gate.y);
                    const bool near = distance <= kCrossingRadius;
                    const bool visiting = keeper->state == PeepState::tendingEnclosure;
                    _wentIn = _wentIn || (visiting && near);
                    if (near)
                    {
                        const auto level = Zoo::GateDoor::LevelFor(
                            kGateTile.toCoordsXY(), kGateEdge, Zoo::GateDoor::CrossingActors());
                        const bool drawn = at.x != kLocationNull && keeper->spriteData.spriteRect.getWidth() > 0;
                        json_t file = nullptr;
                        if (_crossingTicks % kCrossingFrameEveryTicks == 0 && _crossingFrames < kMaxCrossingFrames)
                        {
                            char name[40];
                            std::snprintf(name, sizeof(name), "crossing/crossing-%02u.png", _crossingFrames++);
                            SaveScreenshot(_outDir, name);
                            file = name;
                        }
                        _crossing.push_back({ { "tick", _crossingTicks },
                                              { "file", file },
                                              { "level", level },
                                              { "distance", distance },
                                              { "x", at.x },
                                              { "y", at.y },
                                              { "visible", drawn } });
                    }
                    return _wentIn && !near && !visiting;
                };
            }

            void finish()
            {
                const json_t gate = {
                    { "stills", _stills }, { "crossing", _crossing }, { "staged", _staged }, { "violations", _violations }
                };
                std::ofstream(_outDir / "gate.json") << gate.dump(2) << '\n';
                Log("wrote gate.json (" + std::to_string(_violations.size()) + " violations)");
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

    std::unique_ptr<ITour> CreateM14Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M14Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
