/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M19 tour (build rules and hanging rides): start the game on any zoo park with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=m19 in RCT2 mode (the rides it builds have no open art, D-2808). It replaces the park with the
 * ride-through exhibit (RideThroughExhibit.h) and saves:
 *  - refuse/m19-refuse-<what>.png: the real error window each refusal opens, from the real game action: low track in a
 *    pen, a ride entrance in a pen, a trough on a footing and an animal on a footing; the message is checked against the
 *    refusal's string;
 *  - <ride>/m19-<ride>-grass-empty.png and m19-<ride>-grass-f<n>.png: the ride over the same fenced pen with no animals,
 *    the view held still, first with every train away and then with a car over the pen, so the car's pixels are the
 *    difference (its lowest pixel against its track element's base: the hanging drop, D-2906);
 *  - <ride>/m19-<ride>-f<n>.png: the ride over the zebra pen at zoom 0, kFrames frames kEveryTicks apart, with every
 *    car's and zebra's world and screen position per frame in <ride>/m19-<ride>-frames.csv.
 * <ride> is smono (the suspended monorail) and chairlift. It exits 2 on a violation: a refusal that does not refuse with
 * its message, an exhibit that does not build, or no car reaching the pen within kCarWaitTicks.
 */

#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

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
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/RideEntranceExitPlaceAction.h>
#include <openrct2/actions/ride/RideSetStatusAction.h>
#include <openrct2/actions/scenery/SmallSceneryPlaceAction.h>
#include <openrct2/actions/track/TrackPlaceAction.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/interface/Window.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/opendata/OpenDataRuntime.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/RideThroughExhibit.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string>
#include <variant>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 30;
        constexpr uint32_t kViewSettleTicks = 60;
        constexpr uint32_t kErrorTicks = 8;
        constexpr uint32_t kFrames = 100;
        constexpr uint32_t kGrassFrames = 6;
        constexpr uint32_t kEveryTicks = 10;
        constexpr uint32_t kCarWaitTicks = 12000;
        constexpr uint32_t kRiders = 6;
        // The view centres on the pen's middle at track height. A car is "near" once it is on the ride's line within two
        // tiles of the pen's south fence (it climbs toward -y).
        constexpr TileCoordsXY kViewTile{ 12, 21 };
        constexpr int32_t kNearRows = 2;
        constexpr int32_t kGroundZ = 14 * kCoordsZStep;

        [[noreturn]] void Violation(const std::string& message)
        {
            Log("VIOLATION " + message);
            std::fflush(nullptr);
            std::_Exit(2);
        }

        struct RideRun
        {
            Zoo::RideThroughRide ride;
            const char* name;
        };

        constexpr RideRun kRuns[] = {
            { Zoo::RideThroughRide::suspendedMonorail, "smono" },
            { Zoo::RideThroughRide::chairlift, "chairlift" },
        };

        struct Refusal
        {
            const char* name;
            StringId message;
            std::function<GameActions::Result(RideId)> attempt;
        };

        bool MessageIs(const GameActions::Result& result, StringId id)
        {
            const auto* message = std::get_if<StringId>(&result.errorMessage);
            return message != nullptr && *message == id;
        }

        class M19Tour final : public ITour
        {
        public:
            explicit M19Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                if (OpenData::IsNoRCT2Mode())
                {
                    Log("open mode: the rides have no open art (D-2808), nothing to capture");
                    _steps.push_back([] { QuitShowcase(); });
                    return;
                }
                _steps.push_back([this] { buildRefusalPark(); });
            }

            void tick() override
            {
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
            uint32_t _carWaited{};
            uint32_t _frame{};
            size_t _run{};
            bool _grass{};
            RideId _ride{ RideId::GetNull() };
            std::ofstream _frames;

            void settle(uint32_t ticks = kSettleTicks)
            {
                Drawing::GfxInvalidateScreen();
                _wait = ticks;
            }

            // Replaces the park with the exhibit and puts the view over the pen at zoom 0.
            void buildExhibit(Zoo::RideThroughPen pen, uint32_t riders, Zoo::RideThroughRide ride)
            {
                GetWindowManager()->CloseAll();
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext());
                const auto result = Zoo::BuildRideThrough(builder, pen, riders, ride).finish();
                if (!result.success)
                    Violation("the exhibit: " + result.error);
                _ride = result.rides.front();
                // Building resets the game state, which closes every window (ContextInit), the main view and the window
                // that ticks this tour among them; reopen them as a park load does.
                GameCreateWindows();
                ZooUiShowcaseMaybeStart();
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    const auto centre = kViewTile.toCoordsXY().toTileCentre();
                    WindowScrollToLocation(*main, { centre, MapGetSurfaceElementAt(centre)->getBaseZ() + Zoo::kHangingClimbZ });
                }
            }

            // ---- the refusals ----

            void buildRefusalPark()
            {
                buildExhibit(Zoo::RideThroughPen::zebrasUnderTrack, 0, Zoo::RideThroughRide::monorail);
                std::filesystem::create_directories(_outDir / "refuse");
                auto& objects = GetContext()->GetObjectManager();
                const auto trough = objects.LoadObject("zoo.scenery_small.water_trough") != nullptr
                    ? objects.GetLoadedObjectEntryIndex("zoo.scenery_small.water_trough")
                    : kObjectEntryIndexNull;
                const auto zebra = objects.GetLoadedObjectEntryIndex("zoo.animal.zebra");
                if (trough == kObjectEntryIndexNull || zebra == kObjectEntryIndexNull)
                    Violation("the trough or the zebra object is not loaded");
                const std::vector<Refusal> refusals = {
                    { "low-track", STR_ZOO_TRACK_TOO_LOW_IN_PEN,
                      [](RideId ride) {
                          const GameActions::TrackPlaceAction place(
                              ride, TrackElemType::flat, GetRide(ride)->type,
                              { TileCoordsXY{ 10, 22 }.toCoordsXY(), kGroundZ, 2 }, 0, 0, 0, {}, false);
                          return GameActions::Execute(&place, getGameState());
                      } },
                    { "entrance", STR_ZOO_ENTRANCE_IN_PEN,
                      [](RideId ride) {
                          const GameActions::RideEntranceExitPlaceAction place(
                              TileCoordsXY{ 10, 22 }.toCoordsXY(), 1, ride, StationIndex::FromUnderlying(0), false);
                          return GameActions::Execute(&place, getGameState());
                      } },
                    { "trough-on-footing", STR_ZOO_ON_FOOTING,
                      [trough](RideId) {
                          const auto at = TileCoordsXY{ 12, 20 }.toCoordsXY();
                          const GameActions::SmallSceneryPlaceAction place(
                              { at, kGroundZ, 0 }, 0, trough, Drawing::Colour::black, Drawing::Colour::black,
                              Drawing::Colour::black);
                          return GameActions::Execute(&place, getGameState());
                      } },
                    { "animal-on-footing", STR_ZOO_ON_FOOTING,
                      [zebra](RideId) {
                          const Zoo::AnimalPlaceAction place(TileCoordsXY{ 12, 24 }.toCoordsXY(), zebra);
                          return GameActions::Execute(&place, getGameState());
                      } },
                };
                for (const auto& refusal : refusals)
                {
                    if (std::string_view(refusal.name) == "entrance")
                    {
                        // The exhibit's ride is open, and an open ride refuses any change first: close it, and let the
                        // queued action run.
                        _steps.push_back([this] {
                            const GameActions::RideSetStatusAction close(_ride, RideStatus::closed);
                            GameActions::Execute(&close, getGameState());
                            settle(10);
                        });
                    }
                    _steps.push_back([this, refusal] { refuse(refusal); });
                }
                _steps.push_back([this] { startRun(0); });
                settle(kViewSettleTicks);
            }

            void refuse(const Refusal& refusal)
            {
                GetWindowManager()->CloseByClass(WindowClass::error);
                const auto result = refusal.attempt(_ride);
                if (result.error == GameActions::Status::ok)
                    Violation(std::string(refusal.name) + ": the action was allowed");
                if (!MessageIs(result, refusal.message))
                    Violation(std::string(refusal.name) + ": refused with another message: " + result.getErrorMessage());
                _steps.insert(_steps.begin() + static_cast<std::ptrdiff_t>(_next), [this, name = std::string(refusal.name)] {
                    auto* w = GetWindowManager()->FindByClass(WindowClass::error);
                    if (w == nullptr)
                        Violation(name + ": the error window did not open");
                    LogWindowRect(*w, "refusal " + name);
                    SaveScreenshot(_outDir / "refuse", "m19-refuse-" + name + ".png");
                    GetWindowManager()->CloseByClass(WindowClass::error);
                    settle(2);
                });
                _wait = kErrorTicks;
                Drawing::GfxInvalidateScreen();
            }

            // ---- the rides over the pen ----

            static bool carNearThePen(RideId ride)
            {
                for (const auto* vehicle : EntityList<Vehicle>())
                {
                    if (vehicle->ride != ride)
                        continue;
                    const TileCoordsXY tile{ CoordsXY{ vehicle->x, vehicle->y } };
                    if (tile.x == 12 && tile.y > Zoo::kRideThroughPenTo.y && tile.y <= Zoo::kRideThroughPenTo.y + kNearRows)
                        return true;
                }
                return false;
            }

            void startRun(size_t run)
            {
                _run = run;
                if (_run >= std::size(kRuns))
                {
                    Log("m19 tour done");
                    QuitShowcase();
                    return;
                }
                const auto& current = kRuns[_run];
                std::filesystem::create_directories(_outDir / current.name);
                // The grass twin first: the same fence and ride with no animals, to measure the car against the empty view.
                _grass = true;
                buildExhibit(Zoo::RideThroughPen::grassUnderTrack, kRiders, current.ride);
                _frames.close();
                _frames.open(_outDir / current.name / ("m19-" + std::string(current.name) + "-frames.csv"));
                _frames << "phase,frame,tick,kind,index,x,y,z,screenX,screenY,state\n";
                _steps.push_back([this] { grassEmpty(); });
                settle(kViewSettleTicks);
            }

            void grassEmpty()
            {
                // Every train is still in its station: nothing of the ride is over the pen.
                SaveScreenshot(_outDir / kRuns[_run].name, "m19-" + std::string(kRuns[_run].name) + "-grass-empty.png");
                _carWaited = 0;
                _frame = 0;
                _steps.push_back([this] { waitForCar(); });
                settle(2);
            }

            void waitForCar()
            {
                if (carNearThePen(_ride))
                {
                    const auto count = _grass ? kGrassFrames : kFrames;
                    for (uint32_t frame = 0; frame < count; frame++)
                        _steps.push_back([this, frame] { captureFrame(frame); });
                    _steps.push_back([this] { finishPhase(); });
                    return;
                }
                if (++_carWaited > kCarWaitTicks)
                    Violation(std::string(kRuns[_run].name) + ": no car reached the pen within " + std::to_string(kCarWaitTicks) + " ticks");
                _steps.push_back([this] { waitForCar(); });
            }

            void logPosition(const char* phase, uint32_t frame, const char* kind, uint32_t index, const CoordsXYZ& at, int32_t state)
            {
                const auto screen = WorldToScreen(at);
                _frames << phase << ',' << frame << ',' << getGameState().currentTicks << ',' << kind << ',' << index << ','
                        << at.x << ',' << at.y << ',' << at.z << ',' << (screen.has_value() ? std::to_string(screen->x) : "")
                        << ',' << (screen.has_value() ? std::to_string(screen->y) : "") << ',' << state << '\n';
            }

            void captureFrame(uint32_t frame)
            {
                const char* phase = _grass ? "grass" : "zebras";
                uint32_t car = 0;
                for (const auto* vehicle : EntityList<Vehicle>())
                    logPosition(phase, frame, "car", car++, vehicle->getLocation(), vehicle->num_peeps);
                uint32_t zebra = 0;
                for (const auto* animal : EntityList<Zoo::Animal>())
                    logPosition(phase, frame, "zebra", zebra++, animal->getLocation(), static_cast<int32_t>(animal->state));
                const std::string name = "m19-" + std::string(kRuns[_run].name) + (_grass ? "-grass-f" : "-f") + std::to_string(frame)
                    + ".png";
                SaveScreenshot(_outDir / kRuns[_run].name, name);
                Drawing::GfxInvalidateScreen();
                _wait = kEveryTicks - 1;
            }

            void finishPhase()
            {
                if (_grass)
                {
                    // Then the real exhibit: the zebras under the ride.
                    _grass = false;
                    buildExhibit(Zoo::RideThroughPen::zebrasUnderTrack, kRiders, kRuns[_run].ride);
                    _carWaited = 0;
                    _steps.push_back([this] { waitForCar(); });
                    settle(kViewSettleTicks);
                    return;
                }
                _frames.close();
                _steps.push_back([this, next = _run + 1] { startRun(next); });
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM19Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M19Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
