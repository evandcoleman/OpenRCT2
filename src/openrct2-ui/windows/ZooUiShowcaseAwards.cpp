/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The awards tour (zoo awards update, D-3561): start the game on any zoo park with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=awards. It hands the park a set of zoo awards, opens the park window on its awards page and saves
 * awards-<set>.png for each of three sets that between them show all ten zoo icons. It exits 2 if the page does not
 * open, or if an award does not draw its own icon (the care group's image, not upstream's trophy).
 */

#include "ZooUiShowcaseTour.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/GameState.h>
#include <openrct2/SpriteIds.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/management/Award.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/ParkData.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 20;
        constexpr uint8_t kAwardMonths = 5;
        // Award ids 17..26 in four, four and two, so every zoo icon is on a page once.
        const std::array<std::vector<uint16_t>, 3> kSets{ { { 17, 18, 19, 20 }, { 21, 22, 23, 24 }, { 25, 26 } } };

        class AwardsTour final : public ITour
        {
        public:
            explicit AwardsTour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                for (size_t set = 0; set < kSets.size(); set++)
                {
                    _steps.push_back([this, set] { show(set); });
                    _steps.push_back([this, set] { capture("awards-" + std::to_string(set + 1) + ".png"); });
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
            uint32_t _wait{ 60 };

            [[noreturn]] void fail(const std::string& text)
            {
                Log("VIOLATION " + text);
                std::fflush(nullptr);
                std::_Exit(2);
            }

            void settle()
            {
                Drawing::GfxInvalidateScreen();
                _wait = kSettleTicks;
            }

            void show(size_t set)
            {
                auto& awards = getGameState().park.currentAwards;
                awards.clear();
                for (const auto id : kSets[set])
                {
                    const auto type = static_cast<AwardType>(id);
                    const auto image = AwardGetSprite(type);
                    Log("award " + std::to_string(id) + " draws image " + std::to_string(image));
                    if (image == static_cast<ImageIndex>(SPR_AWARD))
                        fail("award " + std::to_string(id) + " draws the trophy, not its own icon");
                    awards.push_back(Award{ kAwardMonths, type });
                }
                GetWindowManager()->CloseByClass(WindowClass::parkInformation);
                auto* w = ParkAwardsOpen();
                if (w == nullptr)
                    fail("the park window's awards page did not open");
                char rect[96];
                std::snprintf(rect, sizeof(rect), "%dx%d+%d+%d", w->width, w->height, w->windowPos.x, w->windowPos.y);
                Log("window " + std::string(rect));
                settle();
            }

            void capture(const std::string& name)
            {
                SaveScreenshot(_outDir, name);
                settle();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateAwardsTour(std::filesystem::path outDir)
    {
        return std::make_unique<AwardsTour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
