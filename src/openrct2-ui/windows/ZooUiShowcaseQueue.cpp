/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The queue-line tour (D-3831): start the game on any park with ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=queue.
 * It opens the Footpath window, presses the queue button's dropdown and saves `queue-dropdown.png` (the queue surfaces the
 * park offers), picks the first one, lays a four-tile queue line on free owned ground with the same action the window
 * sends, centres the view on it and saves `queue-placed.png`. It exits 2 with a FAIL line if the dropdown lists nothing or
 * no queue line can be placed, 0 otherwise.
 */

#include "Windows.h"
#include "ZooUiShowcaseTour.h"

#include <functional>
#include <openrct2-ui/interface/Dropdown.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/footpath/FootpathPlaceAction.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/interface/Window.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Footpath.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/MapOwnership.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/MinimalPark.h>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kLoadTicks = 60;
        constexpr uint32_t kSettleTicks = 30;
        constexpr int32_t kQueueLength = 4;
        // Footpath.cpp's WIDX_QUEUELINE_TYPE; the window's widget enum is private to it.
        constexpr WidgetIndex kQueueTypeWidget = 5;
        constexpr int32_t kFirstDropdownItem = 0;

        class QueueTour final : public ITour
        {
        public:
            explicit QueueTour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                _steps.push_back([this] { open(); });
                _steps.push_back([this] { pressQueueButton(); });
                _steps.push_back([this] { SaveScreenshot(_outDir, "queue-dropdown.png"); });
                _steps.push_back([this] { pickFirstQueue(); });
                _steps.push_back([this] { placeQueue(); });
                _steps.push_back([this] { SaveScreenshot(_outDir, "queue-placed.png"); });
                _steps.push_back([this] { finish(); });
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
            uint32_t _wait{ kLoadTicks };
            int _exitCode{};

            void settle()
            {
                Drawing::GfxInvalidateScreen();
                _wait = kSettleTicks;
            }

            void fail(const std::string& why)
            {
                Log("FAIL " + why);
                _exitCode = 2;
                _next = _steps.size() - 1; // straight to finish()
            }

            void finish()
            {
                Log(_exitCode == 0 ? "queue tour done" : "queue tour failed");
                QuitShowcase();
                if (_exitCode != 0)
                    std::_Exit(_exitCode);
            }

            WindowBase* footpathWindow() const
            {
                return GetWindowManager()->FindByClass(WindowClass::footpath);
            }

            void open()
            {
                GetWindowManager()->CloseAll();
                if (FootpathOpen() == nullptr)
                    return fail("the Footpath window did not open");
                settle();
            }

            void pressQueueButton()
            {
                auto* w = footpathWindow();
                if (w == nullptr)
                    return fail("the Footpath window closed");
                const auto& button = w->widgets[kQueueTypeWidget];
                Log("queue button visible " + std::to_string(button.isVisible()) + " disabled " + std::to_string(button.flags.has(WidgetFlag::isDisabled)));
                if (!button.isVisible() || button.flags.has(WidgetFlag::isDisabled))
                    return fail("the queue button is not usable");
                w->onMouseDown(kQueueTypeWidget);
                if (gDropdown.numItems == 0)
                    return fail("the queue button lists no queue surface");
                Log("queue dropdown lists " + std::to_string(gDropdown.numItems) + " entries");
                settle();
            }

            void pickFirstQueue()
            {
                auto* w = footpathWindow();
                if (w == nullptr)
                    return fail("the Footpath window closed");
                w->onDropdown(kQueueTypeWidget, kFirstDropdownItem);
                if (!gFootpathSelection.isQueueSelected)
                    return fail("picking a queue surface did not select the queue line");
                settle();
            }

            static bool isFree(const TileCoordsXY& tile)
            {
                const auto* surface = MapGetSurfaceElementAt(tile);
                return surface != nullptr && surface->getOwnership().has(OwnershipFlag::landOwned) && surface->getSlope() == 0
                    && surface->getWaterHeight() == 0 && surface->isLastForTile();
            }

            static std::optional<TileCoordsXY> findRun()
            {
                const auto size = getGameState().mapSize;
                for (int32_t y = 2; y < size.y - 2; y++)
                {
                    for (int32_t x = 2; x < size.x - 2 - kQueueLength; x++)
                    {
                        bool free = true;
                        for (int32_t i = 0; free && i < kQueueLength; i++)
                            free = isFree({ x + i, y });
                        if (free)
                            return TileCoordsXY{ x, y };
                    }
                }
                return std::nullopt;
            }

            void placeQueue()
            {
                const auto start = findRun();
                if (!start.has_value())
                    return fail("no free owned ground for a queue line");
                const auto railings = GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(Zoo::kPathRailingsObject);
                for (int32_t i = 0; i < kQueueLength; i++)
                {
                    const TileCoordsXY tile{ start->x + i, start->y };
                    const auto z = MapGetSurfaceElementAt(tile)->getBaseZ();
                    const auto action = GameActions::FootpathPlaceAction(
                        { tile.toCoordsXY(), z }, FootpathSlope{ FootpathSlopeType::flat, 0 }, gFootpathSelection.queueSurface,
                        railings, kInvalidDirection, PathConstructFlag::IsQueue);
                    const bool wasInUpdateCode = gInUpdateCode;
                    gInUpdateCode = true;
                    const auto result = GameActions::Execute(&action, getGameState());
                    gInUpdateCode = wasInUpdateCode;
                    if (result.error != GameActions::Status::ok)
                        return fail("the queue line was refused at " + std::to_string(tile.x) + "," + std::to_string(tile.y));
                }
                const auto middle = TileCoordsXY{ start->x + kQueueLength / 2, start->y }.toCoordsXY();
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    WindowScrollToLocation(*main, { middle.toTileCentre(), MapGetSurfaceElementAt(middle)->getBaseZ() });
                }
                Log("queue line placed from " + std::to_string(start->x) + "," + std::to_string(start->y));
                settle();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateQueueTour(std::filesystem::path outDir)
    {
        return std::make_unique<QueueTour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
