/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M15 water walk (M15 step 14): start the game on a park with a pond (Duckweed Common) with ZOO_UI_SHOWCASE=<dir>
 * and ZOO_UI_SHOWCASE_TOUR=m15. It centres the main view at zoom 0 on the first water tile, lets the view settle, then
 * saves kFrames consecutive frames kEveryTicks apart as water/m15-water-f<n>.png, so the water animation and the guests
 * on the paths beside it can be watched moving. It exits 2 if the park has no water.
 */

#include "ZooUiShowcaseTour.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kStartTicks = 60;
        constexpr uint32_t kViewSettleTicks = 120;  // the view eases in over about 40 ticks
        constexpr uint32_t kFrames = 16;
        constexpr uint32_t kEveryTicks = 2;

        std::optional<CoordsXYZ> FirstWater()
        {
            const auto& size = getGameState().mapSize;
            for (int32_t y = 1; y < size.y - 1; y++)
            {
                for (int32_t x = 1; x < size.x - 1; x++)
                {
                    const auto at = TileCoordsXY{ x, y }.toCoordsXY();
                    const auto* surface = MapGetSurfaceElementAt(at);
                    if (surface != nullptr && surface->getWaterHeight() > surface->getBaseZ())
                        return CoordsXYZ{ at.toTileCentre(), surface->getWaterHeight() };
                }
            }
            return std::nullopt;
        }

        class M15Tour final : public ITour
        {
        public:
            explicit M15Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
            }

            void tick() override
            {
                if (_wait > 0)
                {
                    _wait--;
                    return;
                }
                if (!_viewed)
                    return view();
                if (_frame >= kFrames)
                    return ContextQuit();
                SaveScreenshot(_outDir / "water", "m15-water-f" + std::to_string(_frame++) + ".png");
                Drawing::GfxInvalidateScreen();
                _wait = kEveryTicks - 1;
            }

        private:
            std::filesystem::path _outDir;
            uint32_t _wait{ kStartTicks };
            bool _viewed{};
            uint32_t _frame{};

            void view()
            {
                const auto water = FirstWater();
                if (!water.has_value())
                {
                    Log("VIOLATION the park has no water");
                    std::fflush(nullptr);
                    std::_Exit(2);
                }
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    WindowScrollToLocation(*main, *water);
                }
                std::filesystem::create_directories(_outDir / "water");
                Drawing::GfxInvalidateScreen();
                _viewed = true;
                _wait = kViewSettleTicks;
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM15Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M15Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
