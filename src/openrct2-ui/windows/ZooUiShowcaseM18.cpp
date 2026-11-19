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
 *    (12, 24) can be checked at native pixels;
 *  - m18-research-animals-tip.png: the funding page with the pointer resting on the Animals priority checkbox and its
 *    tooltip open;
 *  - squeeze/m18-squeeze-f<n>.png: then it replaces the park with a one-tile-wide zebra corridor (x 9, y 8..14) that a
 *    junior coaster climb crosses along y = 11, so the climb's one footing on the corridor, (9, 11), walls the trough
 *    on (9, 13) off from the zebra on (9, 9) (SqueezeCorridor.h). It makes the zebra thirsty and, from the moment it
 *    sets off, saves a frame every kEveryTicks at zoom 0 until a few frames after it drinks, writing its world and
 *    screen position, tile and state per frame to squeeze/m18-squeeze-frames.csv: the squeeze round the pylon
 *    (D-2826, D-2827) and the sort order under the climb can be checked at native pixels.
 * In open mode (ZOO_NO_RCT2) the ride-through exhibit builds with the zoo's own monorail (D-3207) and the tour stops
 * after its frames: the squeeze scene's junior coaster has no open art (the m22b tour checks the open-mode train).
 * It exits 2 on a violation: a window that does not open, a tab problem, the exhibit failing to build, no train
 * reaching the pen within kTrainWaitTicks, no Animals tooltip, a corridor whose crossing is not a footing, or a zebra
 * that does not set off, cross the footing tile and drink within the squeeze limits, or comes within its lane clearance
 * of the pylon (D-2827).
 */

#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

#include <SDL.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/config/Config.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/interface/Window.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/opendata/OpenDataRuntime.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/RideThroughExhibit.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/SqueezeCorridor.h>
#include <openrct2/zoo/entity/FootingLane.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/object/ObjectManager.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 30;
        constexpr uint32_t kHoverTicks = 60; // past the hover delay before a tooltip opens
        constexpr uint32_t kViewSettleTicks = 60;
        constexpr uint32_t kFrames = 90;
        constexpr uint32_t kEveryTicks = 4;
        constexpr uint32_t kTrainWaitTicks = 12000;
        constexpr uint32_t kRiders = 6;
        // The view centres on the pen's middle at track height; a train is "near" once a car is on side B within two
        // tiles of the pen's south fence (it climbs toward -y).
        constexpr TileCoordsXY kViewTile{ 12, 21 };
        constexpr int32_t kNearRows = 2;

        constexpr uint32_t kSetOffTicks = 4000;
        constexpr uint32_t kSqueezeMaxFrames = 600;
        constexpr uint32_t kFramesAfterDrinking = 8;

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
                _steps.push_back([this] { hoverAnimalsCheckbox(); });
                _steps.push_back([this] { capture(WindowClass::tooltip, "m18-research-animals-tip.png"); });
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
            uint32_t _setOffWaited{};
            uint32_t _squeezeFrame{};
            std::optional<uint32_t> _drankAt;
            bool _crossedFooting{};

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

            // Moves the pointer onto the Animals priority checkbox with a mouse-motion event, as the host's mouse
            // would, and leaves it there: the game's own hover (InputUpdateTooltip) opens the tooltip.
            void hoverAnimalsCheckbox()
            {
                auto* w = GetWindowManager()->FindByClass(WindowClass::research);
                if (w == nullptr)
                    Violation("the research window closed");
                for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w->widgets.size()); i++)
                {
                    const auto& widget = w->widgets[i];
                    if (widget.tooltip != STR_ZOO_RESEARCH_CATEGORY_ANIMALS_TIP || !widget.isVisible())
                        continue;
                    const auto at = w->windowPos + ScreenCoordsXY{ widget.left + 20, (widget.top + widget.bottom) / 2 };
                    const auto scale = Config::Get().general.windowScale;
                    SDL_Event motion{};
                    motion.type = SDL_MOUSEMOTION;
                    motion.motion.x = static_cast<int32_t>(at.x * scale);
                    motion.motion.y = static_cast<int32_t>(at.y * scale);
                    if (SDL_PushEvent(&motion) < 0)
                        Violation(std::string("could not move the pointer: ") + SDL_GetError());
                    Log("pointer on the Animals checkbox at " + std::to_string(at.x) + "," + std::to_string(at.y));
                    settle(kHoverTicks);
                    return;
                }
                Violation("the funding page shows no Animals checkbox with its tooltip");
            }

            void buildExhibit()
            {
                // The exhibit's monorail is the zoo's own object in both modes (D-3207), so open mode builds it too; the
                // m22b tour checks that scene's train in open mode.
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
                        if (OpenData::IsNoRCT2Mode())
                        {
                            // The squeeze scene's junior coaster has no open art (M24), so open mode ends with the pass.
                            Log("open mode: the junior coaster has no open art, no squeeze scene");
                            QuitShowcase();
                            return;
                        }
                        buildSqueeze();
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

            static Zoo::Animal* squeezeZebra()
            {
                for (auto* animal : EntityList<Zoo::Animal>())
                    return animal;
                return nullptr;
            }

            void buildSqueeze()
            {
                GetWindowManager()->CloseAll();
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext());
                Zoo::BuildSqueezeCorridor(builder);
                const auto result = builder.finish();
                if (!result.success)
                    Violation("the squeeze corridor: " + result.error);
                GameCreateWindows();
                ZooUiShowcaseMaybeStart();
                _steps.push_back([this] { startSqueeze(); });
                settle(2);
            }

            // The corridor is one pen and its crossing is a footing, so only the squeeze reaches the trough.
            void startSqueeze()
            {
                const auto& pens = Zoo::GetZooState(getGameState()).enclosures.all();
                const auto corridorTiles = static_cast<size_t>(Zoo::kCorridorTo.y - Zoo::kCorridorFrom.y + 1);
                if (pens.size() != 1 || pens.front().tiles.size() != corridorTiles)
                    Violation("the corridor is not one " + std::to_string(corridorTiles) + "-tile pen");
                if (!Zoo::EnclosureMapView().contents(Zoo::kSqueezeFooting).hasFooting)
                    Violation("the climb has no footing on 9,11: nothing to squeeze past");
                auto* zebra = squeezeZebra();
                if (zebra == nullptr)
                    Violation("the corridor has no zebra");
                zebra->fullness = Zoo::Animal::kMaxNeed;
                zebra->thirst = 0;
                Log("squeeze corridor built: footing on 9,11 walls the trough on 9,13 off from the zebra on 9,9");
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    const auto centre = Zoo::kSqueezeFooting.toCoordsXY().toTileCentre();
                    WindowScrollToLocation(*main, { centre, Zoo::kSqueezeGroundZ + Zoo::kClimbZ / 2 });
                }
                std::filesystem::create_directories(_outDir / "squeeze");
                _frames.open(_outDir / "squeeze" / "m18-squeeze-frames.csv");
                _frames << "frame,tick,tileX,tileY,x,y,z,screenX,screenY,state\n";
                _steps.push_back([this] { waitForSetOff(); });
                settle(kViewSettleTicks);
            }

            void waitForSetOff()
            {
                const auto* zebra = squeezeZebra();
                if (zebra != nullptr && zebra->state == Zoo::AnimalState::goingToWater)
                {
                    Log("the zebra sets off for the trough");
                    _steps.push_back([this] { captureSqueezeFrame(); });
                    return;
                }
                if (++_setOffWaited > kSetOffTicks)
                    Violation("the thirsty zebra did not set off within " + std::to_string(kSetOffTicks) + " ticks");
                _steps.push_back([this] { waitForSetOff(); });
            }

            // D-2827: on a footing tile the zebra keeps the lane's clearance from the support's anchor.
            void checkClearance(const Zoo::Animal& zebra, const TileCoordsXY& tile)
            {
                const auto contents = Zoo::EnclosureMapView().contents(tile);
                if (!contents.hasFooting)
                    return;
                const auto* species = GetContext()->GetObjectManager().GetLoadedObject<Zoo::AnimalObject>(zebra.speciesIndex);
                if (species == nullptr)
                    Violation("the zebra has no species");
                const auto anchor = tile.toCoordsXY() + contents.footingAnchor;
                const auto dx = zebra.x - anchor.x;
                const auto dy = zebra.y - anchor.y;
                const auto needed = Zoo::FootingClearance(species->getSpecies().standingHeight);
                if (dx * dx + dy * dy < needed * needed)
                    Violation(
                        "frame " + std::to_string(_squeezeFrame) + ": the zebra on " + std::to_string(zebra.x) + ","
                        + std::to_string(zebra.y) + " is within " + std::to_string(needed) + " of the pylon at "
                        + std::to_string(anchor.x) + "," + std::to_string(anchor.y));
            }

            void captureSqueezeFrame()
            {
                const auto* zebra = squeezeZebra();
                if (zebra == nullptr)
                    Violation("the zebra left the corridor");
                const auto at = zebra->getLocation();
                const TileCoordsXY tile{ CoordsXY{ at.x, at.y } };
                const auto screen = WorldToScreen(at);
                _crossedFooting = _crossedFooting || tile == Zoo::kSqueezeFooting;
                checkClearance(*zebra, tile);
                if (zebra->state == Zoo::AnimalState::drinking && !_drankAt.has_value())
                    _drankAt = _squeezeFrame;
                _frames << _squeezeFrame << ',' << getGameState().currentTicks << ',' << tile.x << ',' << tile.y << ','
                        << at.x << ',' << at.y << ',' << at.z << ',' << (screen.has_value() ? std::to_string(screen->x) : "")
                        << ',' << (screen.has_value() ? std::to_string(screen->y) : "") << ','
                        << static_cast<int32_t>(zebra->state) << '\n';
                SaveScreenshot(_outDir / "squeeze", "m18-squeeze-f" + std::to_string(_squeezeFrame) + ".png");
                _squeezeFrame++;
                if (_drankAt.has_value() && _squeezeFrame > *_drankAt + kFramesAfterDrinking)
                {
                    _frames.close();
                    if (!_crossedFooting)
                        Violation("the zebra drank without crossing the footing tile 9,11");
                    Log("the zebra squeezed past the footing on 9,11 and drank at frame " + std::to_string(*_drankAt));
                    QuitShowcase();
                    return;
                }
                if (_squeezeFrame >= kSqueezeMaxFrames)
                    Violation("the zebra did not drink within " + std::to_string(kSqueezeMaxFrames) + " frames");
                _steps.push_back([this] { captureSqueezeFrame(); });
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
