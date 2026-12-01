/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M12 walk (M12 step 11): start the game with ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=m12. On the title
 * scene it opens the scenario list, saves it as m12-scenario-list.png (every tier heading in view), then points at each
 * M12 scenario in turn, saving m12-scenario-select-<n>.png with that scenario's name and description in the details
 * pane, and logs the window's rectangle for cropping. It exits 2 unless the list's tab holds the five M12 scenarios (it
 * may hold more: M31 adds the pack).
 */

#include "ZooUiShowcaseTour.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/Context.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/Font.h>
#include <openrct2/localisation/LocalisationService.h>
#include <openrct2/scenario/ScenarioCategory.h>
#include <openrct2/scenario/ScenarioRepository.h>
#include <openrct2/scenes/SceneManager.h>
#include <openrct2/ui/WindowManager.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 20;
        // The title sequence's first park, then a few frames.
        constexpr uint32_t kSceneTicks = 150;
        // ScenarioSelect.cpp: a category heading row, and a scenario row without TrueType fonts.
        constexpr int32_t kHeadingRowHeight = 18;
        constexpr int32_t kBitmapFontRowHeight = 24;
        constexpr int32_t kPointerX = 10;
        constexpr std::array<std::string_view, 5> kM12Scenarios = {
            "Duckweed Common", "Harebell Heights", "Slatefall Quarry", "Fernley Breeding Programme", "Marshlight Sanctuary",
        };

        // ScenarioSelect.cpp's GetScenarioListItemSize, whose test reads the other way round to its name.
        int32_t ScenarioRowHeight()
        {
            if (!LocalisationService_UseTrueTypeFont())
                return kBitmapFontRowHeight;
            return FontGetLineHeight(FontStyle::medium) + FontGetLineHeight(FontStyle::small);
        }

        constexpr int32_t kListChrome = 24; // window height minus the list's visible height (title bar and frame)

        // A scenario row as the window lays it out: its name and the middle of its row in the list's scroll.
        struct ScenarioRow
        {
            std::string name;
            int32_t middleY{};
        };

        // The rows of the zoo scenarios' tab, in the window's order: the repository's, with a heading wherever the
        // category changes (ScenarioSelect.cpp, initialiseListItems).
        std::vector<ScenarioRow> ZooScenarioRows()
        {
            const ScenarioIndexEntry* first = nullptr;
            for (size_t i = 0; i < ScenarioRepositoryGetCount() && first == nullptr; i++)
            {
                const auto* entry = ScenarioRepositoryGetByIndex(i);
                if (entry->Name == kM12Scenarios.front())
                    first = entry;
            }
            if (first == nullptr)
                return {};
            std::vector<ScenarioRow> rows;
            const auto rowHeight = ScenarioRowHeight();
            int32_t y = 0;
            std::optional<Scenario::Category> heading;
            for (size_t i = 0; i < ScenarioRepositoryGetCount(); i++)
            {
                const auto* entry = ScenarioRepositoryGetByIndex(i);
                if (entry->SourceGame != first->SourceGame)
                    continue;
                if (heading != entry->Category)
                {
                    heading = entry->Category;
                    y += kHeadingRowHeight;
                }
                rows.push_back({ entry->Name, y + rowHeight / 2 });
                y += rowHeight;
            }
            return rows;
        }

        class M12Tour final : public ITour
        {
        public:
            explicit M12Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                _steps.push_back([this] { openTitle(); });
                _steps.push_back([this] { openScenarioList(); });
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

            void settle(uint32_t ticks = kSettleTicks)
            {
                Drawing::GfxInvalidateScreen();
                _wait = ticks;
            }

            void openTitle()
            {
                auto* sceneManager = GetContext()->GetSceneManager();
                sceneManager->setActiveScene(sceneManager->getTitleScene());
                settle(kSceneTicks);
            }

            void openScenarioList()
            {
                ScenarioselectOpen([](std::string_view) {});
                const auto rows = ZooScenarioRows();
                std::vector<ScenarioRow> m12Rows;
                for (const auto& row : rows)
                    if (std::find(kM12Scenarios.begin(), kM12Scenarios.end(), row.name) != kM12Scenarios.end())
                        m12Rows.push_back(row);
                if (m12Rows.size() != kM12Scenarios.size())
                {
                    Log("VIOLATION the zoo tab does not list the five M12 scenarios (" + std::to_string(m12Rows.size()) + " of "
                        + std::to_string(rows.size()) + " rows)");
                    std::fflush(nullptr);
                    std::_Exit(2);
                }
                _steps.push_back([this] { captureList(); });
                for (size_t i = 0; i < m12Rows.size(); i++)
                {
                    _steps.push_back([this, row = m12Rows[i]] { pointAt(row); });
                    _steps.push_back([this, i, row = m12Rows[i]] { capture(i, row); });
                }
                _steps.push_back([this] { scrollListToEnd(); });
                _steps.push_back([this] { captureListEnd(); });
                _steps.push_back([] { QuitShowcase(); });
                settle();
            }

            void captureList()
            {
                SaveScreenshot(_outDir, "m12-scenario-list.png");
                settle();
            }

            // The list outgrew its window (M32): scroll to the bottom so the last tier and Real Zoos are in view too.
            void scrollListToEnd()
            {
                auto* w = GetWindowManager()->FindByClass(WindowClass::scenarioSelect);
                if (w != nullptr)
                {
                    w->scrolls[0].contentOffsetY = std::max(0, w->scrolls[0].contentHeight - (w->height - kListChrome));
                    w->invalidate();
                }
                settle();
            }

            void captureListEnd()
            {
                SaveScreenshot(_outDir, "m12-scenario-list-end.png");
                settle();
            }

            void pointAt(const ScenarioRow& row)
            {
                auto* w = GetWindowManager()->FindByClass(WindowClass::scenarioSelect);
                if (w == nullptr)
                {
                    Log("VIOLATION the scenario list closed");
                    std::fflush(nullptr);
                    std::_Exit(2);
                }
                w->onScrollMouseOver(0, { kPointerX, row.middleY });
                w->invalidate();
                settle();
            }

            void capture(size_t index, const ScenarioRow& row)
            {
                const auto* w = GetWindowManager()->FindByClass(WindowClass::scenarioSelect);
                if (w != nullptr)
                {
                    char rect[96];
                    std::snprintf(
                        rect, sizeof(rect), "%dx%d+%d+%d", w->width, w->height, w->windowPos.x, w->windowPos.y);
                    Log("window " + std::string(rect) + " showing " + row.name);
                }
                SaveScreenshot(_outDir, "m12-scenario-select-" + std::to_string(index + 1) + ".png");
                settle();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM12Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M12Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
