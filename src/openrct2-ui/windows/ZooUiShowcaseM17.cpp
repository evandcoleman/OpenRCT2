/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M17 tour (playtest fixes): start the game on a zoo park with ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=m17,
 * in either graphics mode. It saves, logging each window's rectangle for cropping:
 *  - m17-new-ride.png: the build window, whose ride tabs a zoo hides (part F);
 *  - m17-finances.png: the finances summary with the zoo's expenditure rows (part G);
 *  - m17-staff-<n>.png: each staff tab the window shows (part D);
 *  - m17-scenery-<group>.png: each zoo scenery group's tab (part E), and m17-scenery-plants-scroll<n>.png, the plants
 *    tab scrolled by n px, so magnified previews cut at the top can be compared with the unscrolled ones;
 *  - m17-guest-watching.png: a guest's window while it watches a pen (part B);
 *  - zebra/m17-zebra-f<n>.png: kZebraFrames frames kZebraEveryTicks apart at zoom 0 on the first zebra, logging its
 *    screen position in each, so its gait can be watched at native pixels (part A).
 * Invariant (part F, D-2714): every visible, enabled tab of a captured window is a full tab and no two overlap. It
 * exits 2 on a violation, a missing zoo scenery group, no zebra, or no guest watching a pen within kGuestWaitTicks.
 */

#include "ZooUiShowcaseTour.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/interface/Widget.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/zoo/entity/Animal.h>
#include <string>
#include <string_view>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 30;
        constexpr uint32_t kGuestWaitTicks = 6000;
        constexpr uint32_t kGuestPollTicks = 20;
        constexpr uint32_t kZebraFrames = 48;
        constexpr uint32_t kZebraEveryTicks = 4;
        constexpr uint32_t kViewSettleTicks = 40;
        constexpr std::string_view kZebraObject = "zoo.animal.zebra";
        constexpr std::array<int32_t, 3> kSceneryScrollOffsets = { 0, 32, 33 };
        // A tab drawn narrower than this is a squashed one (a full tab is 31 wide).
        constexpr int32_t kMinTabWidth = 20;

        struct ZooGroup
        {
            std::string_view objectId;
            std::string_view name;
        };
        constexpr std::array<ZooGroup, 3> kZooGroups = { {
            { "zoo.scenery_group.plants", "plants" },
            { "zoo.scenery_group.fences", "fences" },
            { "zoo.scenery_group.care", "care" },
        } };

        [[noreturn]] void Violation(const std::string& message)
        {
            Log("VIOLATION " + message);
            std::fflush(nullptr);
            std::_Exit(2);
        }

        // Every visible tab is full width and none overlaps another (the M17 playtest saw the build window draw two
        // tab icons on one spot).
        void CheckTabs(const WindowBase& w, const std::string& what)
        {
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
                    Violation(what + ": tab " + std::to_string(i) + " is " + std::to_string(tabs[i]->width()) + " wide");
                for (size_t j = i + 1; j < tabs.size(); j++)
                {
                    if (tabs[i]->left <= tabs[j]->right && tabs[j]->left <= tabs[i]->right)
                        Violation(
                            what + ": tabs " + std::to_string(i) + " and " + std::to_string(j) + " overlap at x "
                            + std::to_string(tabs[j]->left));
                }
            }
        }

        void LogRect(const WindowBase& w, const std::string& what)
        {
            char rect[96];
            std::snprintf(rect, sizeof(rect), "%dx%d+%d+%d", w.width, w.height, w.windowPos.x, w.windowPos.y);
            Log("window " + std::string(rect) + " showing " + what);
        }

        class M17Tour final : public ITour
        {
        public:
            explicit M17Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                _steps.push_back([this] { openNewRide(); });
                _steps.push_back([this] { capture(WindowClass::constructRide, "m17-new-ride.png"); });
                _steps.push_back([this] { openFinances(); });
                _steps.push_back([this] { capture(WindowClass::finances, "m17-finances.png"); });
                _steps.push_back([this] { openStaff(); });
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
            uint32_t _guestWaited{};
            EntityId _zebra{ EntityId::GetNull() };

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
                CheckTabs(*w, name);
                LogRect(*w, name);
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

            void openFinances()
            {
                GetWindowManager()->CloseAll();
                if (FinancesOpen() == nullptr)
                    Violation("the finances window did not open");
                settle();
            }

            void openStaff()
            {
                GetWindowManager()->CloseAll();
                auto* w = StaffListOpen();
                if (w == nullptr)
                    Violation("the staff window did not open");
                size_t shown = 0;
                for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w->widgets.size()); i++)
                {
                    const auto& widget = w->widgets[i];
                    if (widget.type != WidgetType::tab || !widget.isVisible())
                        continue;
                    const auto name = "m17-staff-" + std::to_string(++shown) + ".png";
                    _steps.push_back([this, i] {
                        if (auto* staff = GetWindowManager()->FindByClass(WindowClass::staffList))
                            staff->onMouseDown(i);
                        settle();
                    });
                    _steps.push_back([this, name] { capture(WindowClass::staffList, name); });
                }
                _steps.push_back([this] { openScenery(); });
                settle();
            }

            void openScenery()
            {
                GetWindowManager()->CloseAll();
                // As the toolbar opens it: the window closes itself once its placement tool is not active.
                ToggleSceneryWindow();
                if (GetWindowManager()->FindByClass(WindowClass::scenery) == nullptr)
                    Violation("the scenery window did not open");
                auto& objects = GetContext()->GetObjectManager();
                for (const auto& group : kZooGroups)
                {
                    const auto index = objects.GetLoadedObjectEntryIndex(group.objectId);
                    if (index == kObjectEntryIndexNull)
                        Violation(std::string(group.objectId) + " is not loaded");
                    _steps.push_back([this, index] {
                        WindowScenerySetSelectedTab(index);
                        settle();
                    });
                    _steps.push_back(
                        [this, group] { capture(WindowClass::scenery, "m17-scenery-" + std::string(group.name) + ".png"); });
                }
                // The plants tab (every preview magnified) scrolled so its row is cut at the top, by an even and an
                // odd amount, for the magnified previews' clip (M17 review): compare each with the unscrolled frame.
                const auto plants = objects.GetLoadedObjectEntryIndex(kZooGroups.front().objectId);
                _steps.push_back([this, plants] {
                    WindowScenerySetSelectedTab(plants);
                    settle();
                });
                for (const int32_t offset : kSceneryScrollOffsets)
                {
                    _steps.push_back([this, offset] { scrollScenery(offset); });
                    _steps.push_back(
                        [this, offset] { capture(WindowClass::scenery, "m17-scenery-plants-scroll" + std::to_string(offset) + ".png"); });
                }
                _steps.push_back([this] { findWatchingGuest(); });
                settle();
            }

            void scrollScenery(int32_t offset)
            {
                auto* w = GetWindowManager()->FindByClass(WindowClass::scenery);
                if (w == nullptr)
                    Violation("the scenery window closed");
                w->scrolls[0].contentOffsetY = offset;
                for (const auto& widget : w->widgets)
                {
                    if (widget.type != WidgetType::scroll)
                        continue;
                    Log("scenery list at " + std::to_string(w->windowPos.x + widget.left) + ","
                        + std::to_string(w->windowPos.y + widget.top) + " scrolled " + std::to_string(offset));
                    break;
                }
                w->invalidate();
                settle();
            }

            void findWatchingGuest()
            {
                for (auto* guest : EntityList<Guest>())
                {
                    if (guest->getActionDescription().type != PeepActionDescriptionType::watchingAttraction)
                        continue;
                    GetWindowManager()->CloseAll();
                    if (GuestOpen(guest) == nullptr)
                        Violation("the guest window did not open");
                    _steps.push_back([this] { capture(WindowClass::peep, "m17-guest-watching.png"); });
                    _steps.push_back([this] { viewZebra(); });
                    settle();
                    return;
                }
                _guestWaited += kGuestPollTicks;
                if (_guestWaited > kGuestWaitTicks)
                    Violation("no guest watched a pen within " + std::to_string(kGuestWaitTicks) + " ticks");
                _steps.push_back([this] { findWatchingGuest(); });
                _wait = kGuestPollTicks;
            }

            Zoo::Animal* firstZebra() const
            {
                const auto species = GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(kZebraObject);
                for (auto* animal : EntityList<Zoo::Animal>())
                {
                    if (animal->speciesIndex == species)
                        return animal;
                }
                return nullptr;
            }

            void viewZebra()
            {
                GetWindowManager()->CloseAll();
                auto* zebra = firstZebra();
                if (zebra == nullptr)
                    Violation("the park has no zebra");
                _zebra = zebra->id;
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    WindowScrollToLocation(*main, zebra->getLocation());
                }
                std::filesystem::create_directories(_outDir / "zebra");
                for (uint32_t frame = 0; frame < kZebraFrames; frame++)
                    _steps.push_back([this, frame] { captureZebra(frame); });
                _steps.push_back([] { ContextQuit(); });
                settle(kViewSettleTicks);
            }

            void captureZebra(uint32_t frame)
            {
                const auto* zebra = getGameState().entities.getEntity<Zoo::Animal>(_zebra);
                if (zebra == nullptr)
                    Violation("the zebra left the park");
                const auto screen = WorldToScreen(zebra->getLocation());
                Log("zebra f" + std::to_string(frame) + " at "
                    + (screen.has_value() ? std::to_string(screen->x) + "," + std::to_string(screen->y) : "offscreen"));
                SaveScreenshot(_outDir / "zebra", "m17-zebra-f" + std::to_string(frame) + ".png");
                Drawing::GfxInvalidateScreen();
                _wait = kZebraEveryTicks - 1;
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM17Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M17Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
