/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The new-ride tabs tour (D-3573): start the game on any park with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=newride. It opens the build window, then presses each tab that is shown, in order, and saves
 * the window as `newride-tab<n>.png`, logging the tab's widget and the window's rectangle. It quits after the last.
 */

#include "Windows.h"
#include "ZooUiShowcaseTour.h"

#include <functional>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/GameState.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectLimits.h>
#include <openrct2/object/Object.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Scenery.h>
#include <openrct2/world/ScenerySelection.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kLoadTicks = 60;
        constexpr uint32_t kSettleTicks = 20;
        // NewRide.cpp's WIDX_TAB_1 and its tab count before the research tab (transport .. water, animal houses, shops); the
        // window's widget enum is private to it.
        constexpr WidgetIndex kFirstTabWidget = 4;
        constexpr int32_t kRideTabCount = 7;

        class NewRideTabsTour final : public ITour
        {
        public:
            explicit NewRideTabsTour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                _steps.push_back([this] { open(); });
                for (int32_t tab = 0; tab < kRideTabCount; tab++)
                {
                    _steps.push_back([this, tab] { pressTab(tab); });
                    _steps.push_back([this, tab] { capture(tab); });
                }
                _steps.push_back([] { QuitShowcase(); });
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
            bool _pressed{};
            uint32_t _wait{ kLoadTicks };

            void settle()
            {
                Drawing::GfxInvalidateScreen();
                _wait = kSettleTicks;
            }

            // What the build window's filters see for every ride object the park has loaded: whether it is invented, the
            // ride type's tab and whether the park may build it. Why an invented ride is missing from its tab shows here.
            static void logLoadedRides()
            {
                const auto& gameState = getGameState();
                for (ObjectEntryIndex index = 0; index < kMaxRideObjects; index++)
                {
                    const auto* entry = GetRideEntryByIndex(index);
                    if (entry == nullptr)
                        continue;
                    const auto type = entry->GetFirstNonNullRideType();
                    const auto tab = Sim::NewRideTab(gameState, type);
                    Log(
                        "ride entry " + std::to_string(index) + " type " + std::to_string(type) + " invented "
                        + std::to_string(RideEntryIsInvented(index)) + " tab "
                        + (tab.has_value() ? std::to_string(static_cast<int>(*tab)) : std::string("none")) + " allowed "
                        + std::to_string(Sim::IsRideTypeAllowed(gameState, type, index)));
                }
            }

            // Whether each loaded wall (the encounter kiosk, nets, glass and fences) is invented, so offered in the
            // scenery window's groups.
            static void logLoadedWalls()
            {
                auto& objects = GetContext()->GetObjectManager();
                for (ObjectEntryIndex index = 0; index < kMaxWallSceneryObjects; index++)
                {
                    const auto* object = objects.GetLoadedObject(ObjectType::walls, index);
                    if (object == nullptr)
                        continue;
                    Log(
                        "wall " + std::string(object->GetIdentifier()) + " invented "
                        + std::to_string(SceneryIsInvented(ScenerySelection{ SCENERY_TYPE_WALL, index })));
                }
            }

            // What research still has to invent, by category: an item missing from the build menus may simply be waiting.
            static void logPendingResearch()
            {
                for (const auto& item : getGameState().researchItemsUninvented)
                {
                    Log(
                        "pending research type " + std::to_string(static_cast<int>(item.type)) + " category "
                        + std::to_string(static_cast<int>(item.category)) + " entry " + std::to_string(item.entryIndex)
                        + " ride type " + std::to_string(item.baseRideType));
                }
            }

            void open()
            {
                logPendingResearch();
                logLoadedRides();
                logLoadedWalls();
                GetWindowManager()->CloseAll();
                auto* w = NewRideOpen();
                if (w == nullptr)
                {
                    Log("FAIL the build window did not open");
                    QuitShowcase();
                    return;
                }
                settle();
            }

            void pressTab(int32_t tab)
            {
                auto* w = GetWindowManager()->FindByClass(WindowClass::constructRide);
                if (w == nullptr)
                {
                    Log("FAIL the build window closed");
                    return;
                }
                const auto index = static_cast<WidgetIndex>(kFirstTabWidget + tab);
                _pressed = w->widgets[index].isVisible();
                if (!_pressed)
                {
                    Log("tab " + std::to_string(tab) + " hidden");
                    return;
                }
                w->onMouseDown(index);
                settle();
            }

            void capture(int32_t tab)
            {
                auto* w = GetWindowManager()->FindByClass(WindowClass::constructRide);
                if (!_pressed || w == nullptr)
                    return;
                LogWindowRect(*w, "tab " + std::to_string(tab));
                SaveScreenshot(_outDir, "newride-tab" + std::to_string(tab) + ".png");
                settle();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateNewRideTabsTour(std::filesystem::path outDir)
    {
        return std::make_unique<NewRideTabsTour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
