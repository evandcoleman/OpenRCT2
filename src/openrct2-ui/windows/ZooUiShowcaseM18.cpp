/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M18 tour (zoo rides): start the game on a zoo park with rides off (Duckweed Common) with ZOO_UI_SHOWCASE=<dir>
 * and ZOO_UI_SHOWCASE_TOUR=m18, in either graphics mode. It saves, logging each window's rectangle for cropping:
 *  - m18-new-ride.png: the build window's zoo tabs (Transport, Family rides, Guest services); the tab invariant
 *    (D-2714) holds;
 *  - m18-research.png and m18-research-funding.png: research development and funding, with the zoo's category names
 *    and the Animals priority row; m18-finances-research.png: the same priorities on the Finances research tab;
 *  - ride/m18-ride-f<n>.png: then it replaces the park with the ride-through exhibit (RideThroughExhibit.h: a monorail
 *    loop whose high side crosses a 6x6 zebra pen, six riders sent to it) and, once a train nears the pen, saves
 *    kFrames frames kEveryTicks apart at zoom 0 over the pen, writing every car's and zebra's world and screen position
 *    per frame to ride/m18-ride-frames.csv, so the train's pass, the zebras under it and the footings on (12, 20) and
 *    (12, 24) can be checked at native pixels.
 * In open mode (ZOO_NO_RCT2) no ride has open art, so the park refuses the monorail (D-2808): the tour stops after
 * the research captures.
 * It exits 2 on a violation: a window that does not open, a tab problem, the exhibit failing to build, or no train
 * reaching the pen within kTrainWaitTicks.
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
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/interface/Window.h>
#include <openrct2/opendata/OpenDataRuntime.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/RideThroughExhibit.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 30;
        constexpr uint32_t kViewSettleTicks = 60;
        constexpr uint32_t kFrames = 90;
        constexpr uint32_t kEveryTicks = 4;
        constexpr uint32_t kTrainWaitTicks = 12000;
        constexpr uint32_t kRiders = 6;
        // The view centres on the pen's middle at track height; a train is "near" once a car is on side B within two
        // tiles of the pen's south fence (it climbs toward -y).
        constexpr TileCoordsXY kViewTile{ 12, 21 };
        constexpr int32_t kNearRows = 2;

        [[noreturn]] void Violation(const std::string& message)
        {
            Log("VIOLATION " + message);
            std::fflush(nullptr);
            std::_Exit(2);
        }

        class M18Tour final : public ITour
        {
        public:
            explicit M18Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                _steps.push_back([this] { openNewRide(); });
                _steps.push_back([this] { capture(WindowClass::constructRide, "m18-new-ride.png"); });
                _steps.push_back([this] { openResearch(); });
                _steps.push_back([this] { capture(WindowClass::research, "m18-research.png"); });
                _steps.push_back([this] { researchFunding(); });
                _steps.push_back([this] { capture(WindowClass::research, "m18-research-funding.png"); });
                _steps.push_back([this] { openFinancesResearch(); });
                _steps.push_back([this] { capture(WindowClass::finances, "m18-finances-research.png"); });
                _steps.push_back([this] { buildExhibit(); });
                _steps.push_back([this] { waitForTrain(); });
            }

            void tick() override
            {
                if (_wait > 0)
                {
                    _wait--;
                    return;
                }
                if (_next < _steps.size())
                    _steps[_next++]();
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            size_t _next{};
            uint32_t _wait{ 120 };
            uint32_t _trainWaited{};
            std::ofstream _frames;

            void settle(uint32_t ticks = kSettleTicks)
            {
                Drawing::GfxInvalidateScreen();
                _wait = ticks;
            }

            void capture(WindowClass cls, const std::string& name)
            {
                auto* w = GetWindowManager()->FindByClass(cls);
                if (w == nullptr)
                    Violation(name + ": the window closed");
                if (const auto problem = TabsProblem(*w))
                    Violation(name + ": " + *problem);
                LogWindowRect(*w, name);
                SaveScreenshot(_outDir, name);
                settle();
            }

            void openNewRide()
            {
                GetWindowManager()->CloseAll();
                if (NewRideOpen() == nullptr)
                    Violation("the build window did not open");
                settle();
            }

            void openResearch()
            {
                GetWindowManager()->CloseAll();
                if (ResearchOpen() == nullptr)
                    Violation("the research window did not open");
                settle();
            }

            void openFinancesResearch()
            {
                GetWindowManager()->CloseAll();
                if (FinancesResearchOpen() == nullptr)
                    Violation("the finances window did not open on its research tab");
                settle();
            }

            // The funding page is the research window's second tab.
            void researchFunding()
            {
                auto* w = GetWindowManager()->FindByClass(WindowClass::research);
                if (w == nullptr)
                    Violation("the research window closed");
                int32_t tabs = 0;
                for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w->widgets.size()); i++)
                {
                    if (w->widgets[i].type == WidgetType::tab && ++tabs == 2)
                    {
                        w->onMouseUp(i);
                        settle();
                        return;
                    }
                }
                Violation("the research window has no funding tab");
            }

            void buildExhibit()
            {
                if (OpenData::IsNoRCT2Mode())
                {
                    // No ride has open art yet, so the park refuses the monorail (D-2808): nothing to ride through.
                    Log("open mode: rides without open art are refused (D-2808), no ride-through exhibit");
                    _steps.resize(_next);
                    ContextQuit();
                    return;
                }
                GetWindowManager()->CloseAll();
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext());
                const auto result = Zoo::BuildRideThrough(builder, Zoo::RideThroughPen::zebrasUnderTrack, kRiders).finish();
                if (!result.success)
                    Violation("the ride-through exhibit: " + result.error);
                Log("exhibit built: footings expected on 12,20 and 12,24");
                // Building resets the game state, which closes every window (ContextInit), the main view and the
                // window that ticks this tour among them; reopen them as a park load does.
                GameCreateWindows();
                ZooUiShowcaseMaybeStart();
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    const auto centre = kViewTile.toCoordsXY().toTileCentre();
                    WindowScrollToLocation(*main, { centre, MapGetSurfaceElementAt(centre)->getBaseZ() + Zoo::kClimbZ });
                }
                std::filesystem::create_directories(_outDir / "ride");
                _frames.open(_outDir / "ride" / "m18-ride-frames.csv");
                _frames << "frame,tick,kind,index,x,y,z,screenX,screenY,state\n";
                settle(kViewSettleTicks);
            }

            static bool trainNearThePen()
            {
                for (const auto* vehicle : EntityList<Vehicle>())
                {
                    const TileCoordsXY tile{ CoordsXY{ vehicle->x, vehicle->y } };
                    if (tile.x == 12 && tile.y > Zoo::kRideThroughPenTo.y && tile.y <= Zoo::kRideThroughPenTo.y + kNearRows)
                        return true;
                }
                return false;
            }

            void waitForTrain()
            {
                if (trainNearThePen())
                {
                    for (uint32_t frame = 0; frame < kFrames; frame++)
                        _steps.push_back([this, frame] { captureFrame(frame); });
                    _steps.push_back([this] {
                        _frames.close();
                        ContextQuit();
                    });
                    return;
                }
                if (++_trainWaited > kTrainWaitTicks)
                    Violation("no train reached the pen within " + std::to_string(kTrainWaitTicks) + " ticks");
                _steps.push_back([this] { waitForTrain(); });
            }

            void logPosition(uint32_t frame, const char* kind, uint32_t index, const CoordsXYZ& at, int32_t state)
            {
                const auto screen = WorldToScreen(at);
                _frames << frame << ',' << getGameState().currentTicks << ',' << kind << ',' << index << ',' << at.x << ','
                        << at.y << ',' << at.z << ',' << (screen.has_value() ? std::to_string(screen->x) : "") << ','
                        << (screen.has_value() ? std::to_string(screen->y) : "") << ',' << state << '\n';
            }

            void captureFrame(uint32_t frame)
            {
                uint32_t car = 0;
                for (const auto* vehicle : EntityList<Vehicle>())
                    logPosition(frame, "car", car++, vehicle->getLocation(), vehicle->num_peeps);
                uint32_t zebra = 0;
                for (const auto* animal : EntityList<Zoo::Animal>())
                    logPosition(frame, "zebra", zebra++, animal->getLocation(), static_cast<int32_t>(animal->state));
                SaveScreenshot(_outDir / "ride", "m18-ride-f" + std::to_string(frame) + ".png");
                Drawing::GfxInvalidateScreen();
                _wait = kEveryTicks - 1;
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM18Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M18Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
