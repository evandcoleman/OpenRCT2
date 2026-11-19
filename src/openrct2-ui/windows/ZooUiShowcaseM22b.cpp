/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M22b tour (open art for the zoo monorail): start the game on Duckweed Common with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=m22b, in open mode. It replaces the park with the m18 ride-through exhibit (RideThroughExhibit.h:
 * the monorail loop whose high side crosses a 6x6 zebra pen, six riders sent to it) and saves:
 *  - gallery/m22b-train-r<R>-z<Z>.png: the train over the zebras at camera rotations 0 to 3 and zoom 0, 1 and 2, each
 *    taken with the game paused the tick both cars are over the pen;
 *  - gallery/m22b-station-r<R>.png: the station and its entrance and exit, at zoom 0 in each rotation, with the train
 *    standing at the platform;
 *  - m22b.json: every capture (with the cars' and zebras' world and screen positions) and a per-tick trace of every car
 *    (position, heading, pitch, piece and progress, the image painted and the lowest bogie row, from
 *    MonorailTrainTrace.h), checked offline by tools/zoo-art/m22b_review.py.
 * It exits 2 on a violation: a window that does not open, the exhibit failing to build, no train over the pen or at the
 * platform within kWaitTicks, a car not drawn, a car more than a tick's velocity from where it was, a yaw jumping a
 * frame, or a car off the engine's path point or its bogies off the rail line (the committed paint-truth file).
 */

#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/interface/Window.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/MonorailTrainTrace.h>
#include <openrct2/zoo/harness/RideThroughExhibit.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kViewSettleTicks = 60;
        constexpr uint32_t kPausedFrames = 3;
        constexpr uint8_t kRotations = 4;
        constexpr std::array<uint8_t, 3> kZooms = { 0, 1, 2 };
        constexpr uint32_t kRiders = 6;
        constexpr uint32_t kWaitTicks = 12000;
        constexpr int32_t kAnchorToleranceUnits = 1;
        constexpr int32_t kRowTolerance = 1;
        // The pen's rows the train must be over, both cars, before a still: one tile in from each fence.
        constexpr int32_t kPassFirstRow = Zoo::kRideThroughPenFrom.y + 1;
        constexpr int32_t kPassLastRow = Zoo::kRideThroughPenTo.y - 1;
        constexpr int32_t kPassColumn = 12; // side B runs along x = 12 (RideThroughExhibit.h)
        constexpr const char* kTruthEnv = "ZOO_M22B_TRUTH";
        constexpr const char* kTruthDefault = "docs/zoo/audit/m22b-monorail-paint-truth.json";

        [[noreturn]] void Violation(const std::string& message)
        {
            Log("VIOLATION " + message);
            std::fflush(nullptr);
            std::_Exit(2);
        }

        void SetPaused(bool paused)
        {
            if (paused)
                gGamePaused |= GAME_PAUSED_NORMAL;
            else
                gGamePaused &= static_cast<uint8_t>(~GAME_PAUSED_NORMAL);
        }

        class M22bTour final : public ITour
        {
        public:
            explicit M22bTour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                _steps.push_back([this] { buildExhibit(); });
                for (uint8_t rotation = 0; rotation < kRotations; rotation++)
                {
                    for (const auto zoom : kZooms)
                    {
                        _steps.push_back([this, rotation, zoom] { view(rotation, zoom, kPenView); });
                        _steps.push_back([this] { awaitTrain(&M22bTour::trainOverPen, "over the zebras"); });
                        _steps.push_back([this, rotation, zoom] {
                            capture(
                                "m22b-train-r" + std::to_string(rotation) + "-z" + std::to_string(zoom) + ".png", "pass",
                                rotation, zoom);
                        });
                    }
                }
                for (uint8_t rotation = 0; rotation < kRotations; rotation++)
                {
                    _steps.push_back([this, rotation] { view(rotation, 0, kStationView); });
                    _steps.push_back([this] { awaitTrain(&M22bTour::trainAtPlatform, "at the platform"); });
                    _steps.push_back(
                        [this, rotation] { capture("m22b-station-r" + std::to_string(rotation) + ".png", "station", rotation, 0); });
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
            enum ViewTarget
            {
                kPenView,
                kStationView,
            };

            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            size_t _next{};
            uint32_t _wait{ 120 };
            RideId _ride{ RideId::GetNull() };
            bool _tracing{};
            uint32_t _waited{};
            std::optional<Zoo::MonorailTruth> _truth;
            std::optional<uint32_t> _lastTick;
            std::vector<std::vector<Zoo::CarSample>> _samples;
            std::ostringstream _trace;
            std::ostringstream _captures;
            bool _firstRow{ true };
            bool _firstCapture{ true };

            void settle(uint32_t ticks)
            {
                Drawing::GfxInvalidateScreen();
                _wait = ticks;
            }

            // ---- the exhibit ----

            void buildExhibit()
            {
                const char* truthPath = std::getenv(kTruthEnv);
                _truth = Zoo::MonorailTruth::Load(truthPath != nullptr ? truthPath : kTruthDefault);
                if (!_truth.has_value())
                    Violation(
                        std::string("cannot read the paint-truth file ") + (truthPath != nullptr ? truthPath : kTruthDefault)
                        + " (run from the repository root or set " + kTruthEnv + ")");
                GetWindowManager()->CloseAll();
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext());
                const auto result = Zoo::BuildRideThrough(builder, Zoo::RideThroughPen::zebrasUnderTrack, kRiders, Zoo::RideThroughRide::zooMonorail).finish();
                if (!result.success)
                    Violation("the ride-through exhibit: " + result.error);
                if (result.rides.size() != 1)
                    Violation("the exhibit built " + std::to_string(result.rides.size()) + " rides");
                _ride = result.rides.front();
                // Scripted, not ambient: no mechanic is hired, and a breakdown would stop the train for good.
                getGameState().cheats.disableAllBreakdowns = true;
                // Building resets the game state, which closes every window (ContextInit), the main view and the window
                // that ticks this tour among them; reopen them as a park load does.
                GameCreateWindows();
                ZooUiShowcaseMaybeStart();
                std::filesystem::create_directories(_outDir / "gallery");
                _tracing = true;
                settle(kViewSettleTicks);
            }

            // The train's cars in order.
            std::vector<const Vehicle*> cars() const
            {
                std::vector<const Vehicle*> out;
                const auto* ride = GetRide(_ride);
                if (ride == nullptr)
                    return out;
                for (const auto* v = getGameState().entities.getEntity<Vehicle>(ride->vehicles[0]); v != nullptr;
                     v = v->next_vehicle_on_train.IsNull() ? nullptr : getGameState().entities.getEntity<Vehicle>(v->next_vehicle_on_train))
                    out.push_back(v);
                return out;
            }

            // ---- the camera ----

            void view(uint8_t rotation, uint8_t zoom, ViewTarget target)
            {
                SetPaused(false);
                auto* main = WindowGetMain();
                if (main == nullptr || main->viewport == nullptr)
                    Violation("no main view");
                WindowZoomSet(*main, ZoomLevel{ static_cast<int8_t>(zoom) }, false);
                for (uint8_t turns = 0; turns < kRotations && main->viewport->rotation != rotation; turns++)
                    ViewportRotateSingle(main, 1);
                if (main->viewport->rotation != rotation)
                    Violation("could not turn the camera to rotation " + std::to_string(rotation));
                // The pen's middle at track height; the station's middle at the ground, a little up for its platform.
                const TileCoordsXY tile = target == kPenView ? Zoo::kRideThroughPenFrom + TileCoordsXY{ 3, 2 }
                                                             : Zoo::kRideThroughStation + TileCoordsXY{ 1, 0 };
                const auto centre = tile.toCoordsXY().toTileCentre();
                const int32_t lift = target == kPenView ? Zoo::kClimbZ : 0;
                WindowScrollToLocation(*main, { centre, MapGetSurfaceElementAt(centre)->getBaseZ() + lift });
                Log("view r" + std::to_string(rotation) + " z" + std::to_string(zoom));
                _waited = 0;
                settle(kViewSettleTicks);
            }

            // ---- waiting for the train, then a still taken with the game paused ----

            bool trainOverPen() const
            {
                const auto train = cars();
                if (train.empty())
                    return false;
                return std::all_of(train.begin(), train.end(), [](const Vehicle* v) {
                    const TileCoordsXY tile{ CoordsXY{ v->x, v->y } };
                    return tile.x == kPassColumn && tile.y >= kPassFirstRow && tile.y <= kPassLastRow;
                });
            }

            // The head car stands on the station's tiles: the train has stopped at the platform.
            bool trainAtPlatform() const
            {
                const auto train = cars();
                if (train.empty() || train.front()->velocity != 0)
                    return false;
                const TileCoordsXY tile{ CoordsXY{ train.front()->x, train.front()->y } };
                const auto station = Zoo::kRideThroughStation;
                return tile.y == station.y && tile.x >= station.x && tile.x < station.x + 3;
            }

            // Re-queued every tick until `ready` holds, then pauses the game so the still shows this very tick.
            void awaitTrain(bool (M22bTour::*ready)() const, const char* what)
            {
                if ((this->*ready)())
                {
                    SetPaused(true);
                    settle(kPausedFrames);
                    return;
                }
                if (++_waited > kWaitTicks)
                    Violation(std::string("no train ") + what + " within " + std::to_string(kWaitTicks) + " ticks");
                _steps.insert(_steps.begin() + static_cast<std::ptrdiff_t>(_next), [this, ready, what] { awaitTrain(ready, what); });
            }

            void capture(const std::string& name, const char* kind, uint8_t rotation, uint8_t zoom)
            {
                SaveScreenshot(_outDir / "gallery", name);
                std::ostringstream carJson;
                uint32_t index = 0;
                for (const auto* v : cars())
                {
                    const auto screen = WorldToScreen(v->getLocation());
                    carJson << (index++ == 0 ? "" : ", ") << "{\"x\": " << v->x << ", \"y\": " << v->y << ", \"z\": " << v->z
                            << ", \"screen\": [" << (screen ? screen->x : 0) << ", " << (screen ? screen->y : 0) << "]}";
                }
                std::ostringstream zebraJson;
                index = 0;
                for (const auto* a : EntityList<Zoo::Animal>())
                    zebraJson << (index++ == 0 ? "" : ", ") << "[" << a->x << ", " << a->y << ", " << a->z << "]";
                _captures << (_firstCapture ? "" : ",\n") << "  {\"file\": \"gallery/" << name << "\", \"kind\": \"" << kind
                          << "\", \"tick\": " << getGameState().currentTicks << ", \"rotation\": " << int(rotation)
                          << ", \"zoom\": " << int(zoom) << ", \"cars\": [" << carJson.str() << "], \"zebras\": ["
                          << zebraJson.str() << "]}";
                _firstCapture = false;
                SetPaused(false);
                settle(2);
            }

            // ---- the per-tick trace ----

            uint8_t viewRotation() const
            {
                auto* main = WindowGetMain();
                return main == nullptr || main->viewport == nullptr ? 0 : static_cast<uint8_t>(main->viewport->rotation);
            }

            void traceTick()
            {
                const auto now = getGameState().currentTicks;
                if (_lastTick == now)
                    return;
                _lastTick = now;
                const auto* ride = GetRide(_ride);
                if (ride == nullptr)
                    Violation("the ride vanished at tick " + std::to_string(now));
                auto samples = Zoo::SampleTrain(*ride, now, viewRotation());
                _trace << (_firstRow ? "" : ",\n") << "  {\"tick\": " << now << ", \"rotation\": " << int(viewRotation())
                       << ", \"cars\": [";
                for (size_t i = 0; i < samples.size(); i++)
                {
                    const auto& s = samples[i];
                    _trace << (i == 0 ? "" : ", ") << "[" << s.car << ", " << s.position.x << ", " << s.position.y << ", "
                           << s.position.z << ", " << int(s.yaw) << ", " << int(s.pitch) << ", " << s.velocity << ", "
                           << s.trackLocation.x << ", " << s.trackLocation.y << ", " << s.trackLocation.z << ", "
                           << s.trackType << ", " << int(s.trackDirection) << ", " << s.trackProgress << ", " << int(s.drawn)
                           << ", " << s.image << ", " << int(s.group) << ", " << int(s.rank) << ", " << int(s.paintedYaw)
                           << ", " << s.anchorZ << ", "
                           << (s.bogieBottomRow.has_value() ? std::to_string(*s.bogieBottomRow) : std::string("null")) << "]";
                }
                _trace << "]}";
                _firstRow = false;
                _samples.push_back(std::move(samples));
            }

            void finish()
            {
                _tracing = false;
                std::vector<std::string> problems = Zoo::TrainTraceViolations(_samples);
                std::optional<int32_t> worst;
                for (const auto& tickSamples : _samples)
                {
                    for (const auto& s : tickSamples)
                    {
                        std::optional<int32_t> error;
                        for (auto& v : Zoo::TrainAnchorViolations(*_truth, s, kAnchorToleranceUnits, kRowTolerance, &error))
                            if (problems.size() < 16)
                                problems.push_back(std::move(v));
                        if (error.has_value())
                            worst = std::max(worst.value_or(0), std::abs(*error));
                    }
                }
                std::ofstream out(_outDir / "m22b.json");
                out << "{\"penRows\": [" << Zoo::kRideThroughPenFrom.y << ", " << Zoo::kRideThroughPenTo.y << "], \"station\": ["
                    << Zoo::kRideThroughStation.x << ", " << Zoo::kRideThroughStation.y << "],\n\"captures\": [\n"
                    << _captures.str() << "\n],\n\"trace\": [\n"
                    << _trace.str() << "\n]}\n";
                out.close();
                Log("m22b trace: " + std::to_string(_samples.size()) + " ticks, worst bogie row error "
                    + std::to_string(worst.value_or(0)) + " px");
                if (!problems.empty())
                    Violation("the train trace: " + problems.front() + " (" + std::to_string(problems.size()) + " in all)");
                Log("m22b tour done");
                QuitShowcase();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM22bTour(std::filesystem::path outDir)
    {
        return std::make_unique<M22bTour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
