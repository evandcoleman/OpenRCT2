/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * Developer tool: a scripted tour of the zoo windows that saves a screenshot of each one and
 * quits. It exists because the fork has no way to drive the GUI from a test: start the game
 * on a zoo park with ZOO_UI_SHOWCASE=<output dir> (docs/zoo/BUILD.md). Without the variable
 * nothing here runs.
 *
 * Every step uses the same entry points a player's click reaches: the toolbar's toggle, the
 * placement tool's click handler, viewport picking at the animal's projected screen position
 * (ViewportInteractionLeftClick), and the windows' own mouse handlers.
 */

#include "../interface/ViewportInteraction.h"
#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/config/Config.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/SpriteAudit.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/interface/Screenshot.h>
#include <openrct2/interface/Widget.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/windows/Intent.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/presentation/EnclosureSummary.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows
{
    namespace
    {
        // Widget indices of upstream windows the tour presses (StaffList.cpp, Staff.cpp).
        constexpr WidgetIndex kStaffListZookeepersTab = 8;
        constexpr WidgetIndex kStaffWindowStatsTab = 6;
        // Ticks to wait after opening a window before its screenshot, so it has been drawn.
        constexpr uint32_t kSettleTicks = 20;

        using Showcase::Log;

        OpenRCT2::Zoo::Animal* FirstHousedAnimal()
        {
            for (auto* animal : EntityList<OpenRCT2::Zoo::Animal>())
            {
                if (!animal->enclosure.IsNull())
                    return animal;
            }
            return nullptr;
        }

        Staff* FirstZookeeper()
        {
            for (auto* staff : EntityList<Staff>())
            {
                if (staff->assignedStaffType == StaffType::zookeeper)
                    return staff;
            }
            return nullptr;
        }

        // A tile on the main view that is plain grass outside every fence.
        std::optional<TileCoordsXY> OpenGroundTile(const OpenRCT2::Zoo::EnclosureSummary& pen)
        {
            const TileCoordsXY centre{ CoordsXY{ pen.viewCentre.x, pen.viewCentre.y } };
            for (int32_t dx = 6; dx < 12; dx++)
            {
                const TileCoordsXY candidate{ centre.x + dx, centre.y };
                auto* surface = MapGetSurfaceElementAt(candidate);
                if (surface != nullptr && MapGetPathElementAt({ candidate, surface->baseHeight }) == nullptr)
                    return candidate;
            }
            return std::nullopt;
        }

        // The M2 tour: the zoo windows on one park.
        class M2Tour final : public Showcase::ITour
        {
        public:
            explicit M2Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                buildSteps();
            }

            void tick() override
            {
                if (_wait > 0)
                {
                    _wait--;
                    return;
                }
                // A step that moved the view captures only once it has eased in and stands still (as m10 does).
                if (_settling)
                {
                    if (!_still.tick())
                        return;
                    _settling = false;
                }
                if (_next >= _steps.size())
                    return;
                _steps[_next++]();
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            size_t _next{};
            Showcase::StillView _still;
            bool _settling{};
            uint32_t _wait{ 60 }; // let the park load and the first frames draw
            std::optional<OpenRCT2::Zoo::EnclosureSummary> _pen;

            void settle()
            {
                // Redraw everything, so closed windows leave no stale pixels in the next capture.
                Drawing::GfxInvalidateScreen();
                _wait = kSettleTicks;
                _still.reset();
                _settling = true;
            }

            void screenshot(const std::string& name)
            {
                Showcase::SaveScreenshot(_outDir, name);
            }

            static void closeZooAndStaffWindows()
            {
                auto* windowMgr = GetWindowManager();
                for (auto cls : { WindowClass::zooAnimalPlace, WindowClass::zooAnimal, WindowClass::zooEnclosure,
                                  WindowClass::staffList, WindowClass::peep, WindowClass::error })
                    windowMgr->CloseByClass(cls);
            }

            void buildSteps()
            {
                _steps = {
                    [this] { centreOnPen(); },
                    [this] { screenshot("m2-main-view.png"); },
                    [this] { openPlacementTool(); },
                    [this] { screenshot("m2-animal-place.png"); },
                    [this] { placeOutsideFence(); },
                    [this] { screenshot("m2-area-not-enclosed.png"); },
                    [this] { clickAnimal(); },
                    [this] { screenshot("m2-animal-window.png"); },
                    [this] { openEnclosureFromAnimalWindow(); },
                    [this] { screenshot("m2-enclosure-window.png"); },
                    [this] { openStaffListZookeepers(); },
                    [this] { screenshot("m2-staff-zookeepers.png"); },
                    [this] { openZookeeperStats(); },
                    [this] { screenshot("m2-zookeeper-window.png"); },
                    [] {
                        Log("done");
                        Showcase::QuitShowcase();
                    },
                };
            }

            void centreOnPen()
            {
                const auto& enclosures = OpenRCT2::Zoo::GetZooState(getGameState()).enclosures.all();
                if (enclosures.empty())
                {
                    Log("FAIL no enclosure in this park");
                    Showcase::QuitShowcase();
                    return;
                }
                _pen = OpenRCT2::Zoo::SummariseEnclosure(getGameState(), enclosures.front().id);
                if (auto* main = WindowGetMain(); main != nullptr && _pen.has_value())
                    WindowScrollToLocation(*main, _pen->viewCentre);
                settle();
            }

            void openPlacementTool()
            {
                // The toolbar's Zoo button calls exactly this.
                ZooAnimalPlaceToggle();
                if (_pen.has_value())
                    ZooAnimalPlacePreview(TileCoordsXY{ CoordsXY{ _pen->viewCentre.x, _pen->viewCentre.y } });
                settle();
            }

            void placeOutsideFence()
            {
                const auto tile = _pen.has_value() ? OpenGroundTile(*_pen) : std::nullopt;
                if (!tile.has_value())
                {
                    Log("FAIL no open tile next to the pen");
                    return;
                }
                ZooAnimalPlacePreview(*tile);
                ZooAnimalPlaceClick(*tile);
                Log(std::string("not-enclosed error window ")
                    + (GetWindowManager()->FindByClass(WindowClass::error) != nullptr ? "shown" : "MISSING"));
                settle();
            }

            void clickAnimal()
            {
                closeZooAndStaffWindows();
                auto* animal = FirstHousedAnimal();
                if (animal == nullptr)
                {
                    Log("FAIL no housed animal");
                    return;
                }
                // Aim a little above the feet, inside the sprite.
                const auto feet = Showcase::WorldToScreen(animal->getLocation());
                if (!feet.has_value())
                    return;
                const auto click = *feet + ScreenCoordsXY{ 0, -6 };
                ViewportInteractionLeftClick(click);
                const auto* opened = GetWindowManager()->FindByNumber(WindowClass::zooAnimal, animal->id.ToUnderlying());
                Log(std::string("viewport pick of animal ") + std::to_string(animal->id.ToUnderlying()) + " at ("
                    + std::to_string(click.x) + "," + std::to_string(click.y) + "): " + (opened ? "window opened" : "MISSED"));
                if (opened == nullptr)
                    ZooAnimalOpen(animal->id);
                settle();
            }

            void openEnclosureFromAnimalWindow()
            {
                auto* animal = FirstHousedAnimal();
                if (animal != nullptr)
                    ZooEnclosureOpen(animal->enclosure);
                settle();
            }

            void openStaffListZookeepers()
            {
                closeZooAndStaffWindows();
                auto* w = ContextOpenWindow(WindowClass::staffList);
                if (w != nullptr)
                    w->onMouseDown(kStaffListZookeepersTab);
                settle();
            }

            void openZookeeperStats()
            {
                closeZooAndStaffWindows();
                auto* keeper = FirstZookeeper();
                if (keeper == nullptr)
                {
                    Log("FAIL no zookeeper");
                    return;
                }
                auto intent = Intent(WindowClass::peep);
                intent.PutExtra(INTENT_EXTRA_PEEP, keeper);
                auto* w = ContextOpenIntent(&intent);
                if (w != nullptr)
                    w->onMouseUp(kStaffWindowStatsTab);
                settle();
            }
        };

        // Drives the Showcase from the window update loop; never drawn.
        class ShowcaseDriver final : public Window
        {
        public:
            explicit ShowcaseDriver(Showcase::ITour& tour)
                : _tour(tour)
            {
            }

            void onOpen() override
            {
                setWidgets(_widgets);
            }

            void onUpdate() override
            {
                _tour.tick();
            }

            void onDraw(Drawing::RenderTarget&) override
            {
            }

        private:
            static constexpr std::array<Widget, 1> _widgets = { makeWidget(
                { 0, 0 }, { 1, 1 }, WidgetType::empty, WindowColour::primary) };
            Showcase::ITour& _tour;
        };

        // The process's tour: it outlives its driver window, which park loads and scene changes close.
        std::unique_ptr<Showcase::ITour> sTour;

        std::unique_ptr<Showcase::ITour> CreateTour(const std::filesystem::path& outDir)
        {
            const char* tour = std::getenv("ZOO_UI_SHOWCASE_TOUR");
            if (tour != nullptr && std::string_view(tour) == "m8")
                return Showcase::CreateM8Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m9")
                return Showcase::CreateM9Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m10")
                return Showcase::CreateM10Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m11")
                return Showcase::CreateM11Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m12")
                return Showcase::CreateM12Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m13")
                return Showcase::CreateM13Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m14")
                return Showcase::CreateM14Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m15")
                return Showcase::CreateM15Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m17")
                return Showcase::CreateM17Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m18")
                return Showcase::CreateM18Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m19")
                return Showcase::CreateM19Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m20")
                return Showcase::CreateM20Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m21b")
                return Showcase::CreateM21bTour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m21c")
                return Showcase::CreateM21cTour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m22a")
                return Showcase::CreateM22aTour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m22b")
                return Showcase::CreateM22bTour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m23")
                return Showcase::CreateM23Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "m24")
                return Showcase::CreateM24Tour(outDir);
            if (tour != nullptr && std::string_view(tour) == "newride")
                return Showcase::CreateNewRideTabsTour(outDir);
            if (tour != nullptr && std::string_view(tour) == "queue")
                return Showcase::CreateQueueTour(outDir);
            if (tour != nullptr && std::string_view(tour) == "habitat")
                return Showcase::CreateHabitatTour(outDir);
            if (tour != nullptr && std::string_view(tour) == "awards")
                return Showcase::CreateAwardsTour(outDir);
            if (tour != nullptr && std::string_view(tour) == "alist")
                return Showcase::CreateAnimalListTour(outDir);
            if (tour != nullptr && std::string_view(tour) == "animalmove")
                return Showcase::CreateMoveTour(outDir);
            return std::make_unique<M2Tour>(outDir);
        }
    } // namespace

    namespace Showcase
    {
        std::optional<std::string> TabsProblem(const WindowBase& w)
        {
            // A tab drawn narrower than this is a squashed one (a full tab is 31 wide).
            constexpr int32_t kMinTabWidth = 20;
            // A disabled tab is not drawn (WindowAlignTabs parks it at x 0), so only enabled ones count.
            std::vector<const Widget*> tabs;
            for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w.widgets.size()); i++)
            {
                const auto& widget = w.widgets[i];
                if (widget.type == WidgetType::tab && widget.isVisible() && !widgetIsDisabled(w, i))
                    tabs.push_back(&widget);
            }
            for (size_t i = 0; i < tabs.size(); i++)
            {
                if (tabs[i]->width() < kMinTabWidth)
                    return "tab " + std::to_string(i) + " is " + std::to_string(tabs[i]->width()) + " wide";
                for (size_t j = i + 1; j < tabs.size(); j++)
                {
                    if (tabs[i]->left <= tabs[j]->right && tabs[j]->left <= tabs[i]->right)
                        return "tabs " + std::to_string(i) + " and " + std::to_string(j) + " overlap at x "
                            + std::to_string(tabs[j]->left);
                }
            }
            return std::nullopt;
        }

        void LogWindowRect(const WindowBase& w, const std::string& what)
        {
            char rect[96];
            std::snprintf(rect, sizeof(rect), "%dx%d+%d+%d", w.width, w.height, w.windowPos.x, w.windowPos.y);
            Log("window " + std::string(rect) + " showing " + what);
        }

        std::optional<ScreenCoordsXY> WorldToScreen(const CoordsXYZ& world)
        {
            auto* main = WindowGetMain();
            if (main == nullptr || main->viewport == nullptr)
                return std::nullopt;
            const auto& vp = *main->viewport;
            const auto projected = Translate3DTo2DWithZ(vp.rotation, world);
            const ScreenCoordsXY relative{ vp.zoom.ApplyInversedTo(projected.x - vp.viewPos.x),
                                           vp.zoom.ApplyInversedTo(projected.y - vp.viewPos.y) };
            return vp.pos + relative;
        }

        std::optional<ScreenCoordsXY> MainViewPosition()
        {
            const auto* main = WindowGetMain();
            return main != nullptr && main->viewport != nullptr ? std::optional(main->viewport->viewPos) : std::nullopt;
        }

        void Log(const std::string& message)
        {
            std::fprintf(stdout, "[zoo-ui-showcase] %s\n", message.c_str());
            std::fflush(stdout);
        }

        void SaveScreenshot(const std::filesystem::path& outDir, const std::string& name)
        {
            // The sprite audit (ZOO_SPRITE_AUDIT) attributes what is drawn from here on to this still (D-2303).
            SpriteAudit::SetContext(std::filesystem::path(name).stem().string());
            const auto saved = ScreenshotDump();
            if (saved.empty())
            {
                Log("FAIL screenshot " + name);
                return;
            }
            std::error_code ec;
            const auto target = outDir / name;
            std::filesystem::rename(saved, target, ec);
            if (ec)
                std::filesystem::copy_file(saved, target, std::filesystem::copy_options::overwrite_existing, ec);
            Log((ec ? "FAIL save " : "saved ") + target.string());
        }
    } // namespace Showcase

    void ZooUiShowcaseMaybeStart()
    {
        const char* outDir = std::getenv("ZOO_UI_SHOWCASE");
        if (outDir == nullptr || *outDir == '\0')
            return;
        auto* windowMgr = GetWindowManager();
        if (windowMgr->FindByClass(WindowClass::zooUiShowcase) != nullptr)
            return;

        if (sTour == nullptr)
        {
            // The host's real mouse must not scroll the view mid-tour (in memory only; not saved).
            Config::Get().general.edgeScrolling = false;

            std::error_code ec;
            std::filesystem::create_directories(outDir, ec);
            Log(std::string("writing to ") + outDir);
            sTour = CreateTour(std::filesystem::path(outDir));
        }
        windowMgr->Create<ShowcaseDriver>(
            WindowClass::zooUiShowcase, ScreenCoordsXY{ 0, 0 }, ScreenSize{ 1, 1 },
            { WindowFlag::transparent, WindowFlag::noBackground, WindowFlag::noTitleBar, WindowFlag::stickToBack },
            *sTour);
    }
} // namespace OpenRCT2::Ui::Windows
