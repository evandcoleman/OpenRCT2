/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M22a tour (open art for the zoo carousel): start the game on Duckweed Common with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=m22a, in open mode. It saves:
 *  - m22a-new-ride-family.png: the build window on its Family rides tab, which lists the zoo carousel in open mode;
 *  - gallery/m22a-carousel-r<R>-z<Z>.png: the carousel turning with riders aboard, at camera rotations 0 to 3 and zoom
 *    0, 1 and 2 (riders are drawn at zoom 0 only, MerryGoRound.cpp);
 *  - frames/m22a-carousel-r<R>-f<N>.png: consecutive frames of the turning carousel at zoom 0 in rotations 0 and 2;
 *  - m22a.json: every capture and a per-tick trace of the carousel (animation frame, orientation, riders aboard, status)
 *    and of its four guests (position, hidden, state, sub-state), checked offline by tools/zoo-art/m22a_review.py.
 * It exits 2 on a violation: a window that does not open, a tab problem, the park not building, a guest vanishing or
 * moving more than a walking step in a tick, a guest hidden other than while aboard, a painted rider count that is not
 * the hidden guest count, or the carousel not running with riders within kBoardTicks.
 */

#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/interface/Window.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <sstream>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 30;
        constexpr uint32_t kViewSettleTicks = 60;
        constexpr uint8_t kRotations = 4;
        constexpr std::array<uint8_t, 3> kZooms = { 0, 1, 2 };
        // The new-ride window's Family rides tab is its second tab widget (NewRide.cpp: GENTLE_TAB).
        constexpr int32_t kFamilyTab = 2;

        constexpr std::string_view kCarousel = "zoo.ride.carousel";
        constexpr uint8_t kLandHeight = 14;
        constexpr TileCoordsXY kCentre{ 8, 8 };
        constexpr TileCoordsXY kEntrance{ 8, 6 };
        constexpr TileCoordsXY kExit{ 8, 10 };
        // The guests start in front of the entrance: the carousel seats riders in pairs (Vehicle::IsUsedInPairs).
        constexpr TileCoordsXY kRidersFrom{ 8, 5 };
        constexpr uint32_t kGuests = 4;
        constexpr uint32_t kBoardTicks = 3000;
        constexpr uint32_t kMinRiders = 2;
        constexpr int32_t kMaxStepPerTick = 4;
        constexpr std::array<uint8_t, 2> kFrameRotations = { 0, 2 };
        constexpr uint32_t kFrames = 24;
        constexpr uint32_t kFrameEvery = 2;

        [[noreturn]] void Violation(const std::string& message)
        {
            Log("VIOLATION " + message);
            std::fflush(nullptr);
            std::_Exit(2);
        }

        class M22aTour final : public ITour
        {
        public:
            explicit M22aTour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                _steps.push_back([this] { openFamily(); });
                _steps.push_back([this] { captureFamily(); });
                _steps.push_back([this] { buildScene(); });
                _steps.push_back([this] { awaitRiders(); });
                for (uint8_t rotation = 0; rotation < kRotations; rotation++)
                {
                    for (const auto zoom : kZooms)
                    {
                        _steps.push_back([this, rotation, zoom] { view(rotation, zoom); });
                        _steps.push_back([this, rotation, zoom] {
                            capture(
                                _outDir / "gallery",
                                "m22a-carousel-r" + std::to_string(rotation) + "-z" + std::to_string(zoom) + ".png",
                                rotation, zoom);
                            settle(2);
                        });
                    }
                }
                for (const auto rotation : kFrameRotations)
                {
                    _steps.push_back([this, rotation] { view(rotation, 0); });
                    for (uint32_t f = 0; f < kFrames; f++)
                    {
                        _steps.push_back([this, rotation, f] {
                            capture(
                                _outDir / "frames",
                                "m22a-carousel-r" + std::to_string(rotation) + "-f" + std::to_string(f) + ".png", rotation,
                                0);
                            settle(kFrameEvery);
                        });
                    }
                }
                _steps.push_back([this] { finish(); });
            }

            void tick() override
            {
                if (_tracing)
                    traceTick();
                if (_wait > 0)
                {
                    _wait--;
                    return;
                }
                if (_next < _steps.size())
                {
                    auto step = std::move(_steps[_next++]);
                    step();
                }
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            size_t _next{};
            uint32_t _wait{ 120 };
            RideId _ride{ RideId::GetNull() };
            std::vector<EntityId> _guests;
            bool _tracing{};
            uint32_t _boardTicks{};
            std::optional<uint32_t> _lastTick;
            std::vector<CoordsXYZ> _lastPos;
            std::vector<bool> _lastHidden;
            std::ostringstream _trace;
            std::ostringstream _captures;
            bool _firstRow{ true };
            bool _firstCapture{ true };

            void settle(uint32_t ticks = kSettleTicks)
            {
                Drawing::GfxInvalidateScreen();
                _wait = ticks;
            }

            // ---- the build window ----

            void openFamily()
            {
                GetWindowManager()->CloseAll();
                auto* w = NewRideOpen();
                if (w == nullptr)
                    Violation("the build window did not open");
                int32_t tabs = 0;
                for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w->widgets.size()); i++)
                {
                    if (w->widgets[i].type == WidgetType::tab && ++tabs == kFamilyTab)
                    {
                        w->onMouseDown(i);
                        settle();
                        return;
                    }
                }
                Violation("the build window has no Family rides tab");
            }

            void captureFamily()
            {
                auto* w = GetWindowManager()->FindByClass(WindowClass::constructRide);
                if (w == nullptr)
                    Violation("the build window closed");
                if (const auto problem = TabsProblem(*w))
                    Violation("m22a-new-ride-family.png: " + *problem);
                LogWindowRect(*w, "m22a-new-ride-family.png");
                SaveScreenshot(_outDir, "m22a-new-ride-family.png");
                GetWindowManager()->CloseAll();
                settle();
            }

            // ---- the carousel ----

            void buildScene()
            {
                GetWindowManager()->CloseAll();
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext());
                builder.map(18, 18)
                    .flatLand(kLandHeight)
                    .ownAll()
                    .loadObject(Zoo::ScriptedParkBuilder::kDefaultSpecies)
                    .pathLine({ 2, 5 }, { 12, 5 })
                    .pathLine({ 12, 5 }, { 12, 11 })
                    .pathLine({ 12, 11 }, { 8, 11 });
                const auto z = MapGetSurfaceElementAt(kCentre)->getBaseZ();
                builder.ride(kCarousel)
                    .track(TrackElemType::flatTrack3x3, kCentre, 0, z)
                    .rideEntrance(kEntrance)
                    .rideExit(kExit)
                    .openRide()
                    .boardRiders(kRidersFrom, kGuests);
                const auto result = builder.finish();
                if (!result.success)
                    Violation("the scene: " + result.error);
                if (result.rides.size() != 1 || result.riders.size() != kGuests)
                    Violation("the scene built " + std::to_string(result.rides.size()) + " rides and "
                              + std::to_string(result.riders.size()) + " guests");
                _ride = result.rides.front();
                _guests = result.riders;
                _lastPos.assign(kGuests, {});
                _lastHidden.assign(kGuests, false);
                // Scripted, not ambient: no mechanic is hired, and a breakdown would stop the carousel for good.
                getGameState().cheats.disableAllBreakdowns = true;
                // Building resets the game state, which closes every window; reopen them as a park load does.
                GameCreateWindows();
                ZooUiShowcaseMaybeStart();
                std::filesystem::create_directories(_outDir / "gallery");
                std::filesystem::create_directories(_outDir / "frames");
                _tracing = true;
                view(0, 0);
            }

            Vehicle* vehicle()
            {
                auto* ride = GetRide(_ride);
                return ride == nullptr ? nullptr : getGameState().entities.getEntity<Vehicle>(ride->vehicles[0]);
            }

            // Re-queued every tick until the carousel turns with riders aboard.
            void awaitRiders()
            {
                auto* v = vehicle();
                if (v != nullptr && v->status == Vehicle::Status::rotating && v->num_peeps >= kMinRiders)
                {
                    Log("the carousel turns with " + std::to_string(v->num_peeps) + " riders after "
                        + std::to_string(_boardTicks) + " ticks");
                    return;
                }
                if (++_boardTicks > kBoardTicks)
                    Violation("the carousel did not turn with riders within " + std::to_string(kBoardTicks) + " ticks");
                _steps.insert(_steps.begin() + static_cast<std::ptrdiff_t>(_next), [this] { awaitRiders(); });
            }

            void view(uint8_t rotation, uint8_t zoom)
            {
                auto* main = WindowGetMain();
                if (main == nullptr || main->viewport == nullptr)
                    Violation("no main view");
                WindowZoomSet(*main, ZoomLevel{ static_cast<int8_t>(zoom) }, false);
                for (uint8_t turns = 0; turns < kRotations && main->viewport->rotation != rotation; turns++)
                    ViewportRotateSingle(main, 1);
                if (main->viewport->rotation != rotation)
                    Violation("could not turn the camera to rotation " + std::to_string(rotation));
                const auto centre = kCentre.toCoordsXY().toTileCentre();
                WindowScrollToLocation(*main, { centre, kLandHeight * kCoordsZStep });
                Log("view r" + std::to_string(rotation) + " z" + std::to_string(zoom));
                settle(kViewSettleTicks);
            }

            void capture(const std::filesystem::path& dir, const std::string& name, uint8_t rotation, uint8_t zoom)
            {
                SaveScreenshot(dir, name);
                const auto centre = WorldToScreen({ kCentre.toCoordsXY().toTileCentre(), kLandHeight * kCoordsZStep });
                auto* v = vehicle();
                _captures << (_firstCapture ? "" : ",\n") << "  {\"file\": \""
                          << std::filesystem::relative(dir / name, _outDir).generic_string() << "\", \"tick\": "
                          << getGameState().currentTicks << ", \"rotation\": " << int(rotation) << ", \"zoom\": " << int(zoom)
                          << ", \"centre\": [" << (centre ? centre->x : 0) << ", " << (centre ? centre->y : 0)
                          << "], \"frame\": " << (v ? int(v->flatRideAnimationFrame) : -1)
                          << ", \"ridersAboard\": " << (v ? int(v->num_peeps) : 0) << "}";
                _firstCapture = false;
            }

            void traceTick()
            {
                const auto now = getGameState().currentTicks;
                if (_lastTick == now)
                    return;
                auto* v = vehicle();
                uint32_t hidden = 0;
                std::ostringstream guests;
                for (size_t i = 0; i < _guests.size(); i++)
                {
                    auto* g = getGameState().entities.getEntity<Guest>(_guests[i]);
                    if (g == nullptr)
                        Violation("guest " + std::to_string(i) + " vanished at tick " + std::to_string(now));
                    const auto pos = g->getLocation();
                    const bool isHidden = pos.x == kLocationNull;
                    const bool aboard = g->state == PeepState::onRide
                        || (g->state == PeepState::leavingRide && g->rideSubState == PeepRideSubState::leaveVehicle);
                    if (isHidden != aboard)
                        Violation("guest " + std::to_string(i) + (isHidden ? " hidden" : " drawn") + " in state "
                                  + std::to_string(int(g->state)) + " at tick " + std::to_string(now));
                    if (_lastTick.has_value() && !isHidden && !_lastHidden[i])
                    {
                        const auto dt = static_cast<int32_t>(now - *_lastTick);
                        const auto step = std::max(
                            { std::abs(pos.x - _lastPos[i].x), std::abs(pos.y - _lastPos[i].y),
                              std::abs(pos.z - _lastPos[i].z) });
                        if (step > kMaxStepPerTick * dt)
                            Violation("guest " + std::to_string(i) + " jumped " + std::to_string(step) + " at tick "
                                      + std::to_string(now));
                    }
                    hidden += isHidden;
                    _lastPos[i] = pos;
                    _lastHidden[i] = isHidden;
                    guests << (i == 0 ? "" : ", ") << "[" << pos.x << ", " << pos.y << ", " << pos.z << ", "
                           << int(isHidden) << ", " << int(g->state) << ", " << int(g->rideSubState) << "]";
                }
                if (v != nullptr && v->num_peeps != hidden)
                    Violation("tick " + std::to_string(now) + ": " + std::to_string(v->num_peeps) + " riders painted for "
                              + std::to_string(hidden) + " hidden guests");
                _trace << (_firstRow ? "" : ",\n") << "  {\"tick\": " << now << ", \"frame\": "
                       << (v ? int(v->flatRideAnimationFrame) : -1) << ", \"orientation\": " << (v ? int(v->orientation) : 0)
                       << ", \"ridersAboard\": " << (v ? int(v->num_peeps) : 0) << ", \"status\": "
                       << (v ? int(v->status) : -1) << ", \"guests\": [" << guests.str() << "]}";
                _firstRow = false;
                _lastTick = now;
            }

            void finish()
            {
                _tracing = false;
                std::ofstream out(_outDir / "m22a.json");
                out << "{\"centreTile\": [" << kCentre.x << ", " << kCentre.y << "], \"exitTile\": [" << kExit.x << ", "
                    << kExit.y << "],\n\"captures\": [\n"
                    << _captures.str() << "\n],\n\"trace\": [\n"
                    << _trace.str() << "\n]}\n";
                out.close();
                Log("m22a tour done");
                QuitShowcase();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM22aTour(std::filesystem::path outDir)
    {
        return std::make_unique<M22aTour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
