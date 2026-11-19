/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M8 walk (PLAN M8 step 10, invariant B4): start the game on a zoo park with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=m8. On the zoo park it opens New Ride from the toolbar and with F5, a stall's ride window,
 * Research funding, the staff list and the scenario objective dropdown; then the title screen's toolbox; then
 * EverythingPark's toolbar and New Ride. Each step's visible widgets and dropdown rows go to <dir>/walk.json with a
 * screenshot. It exits 2 when the zoo park offers ride construction beyond its family rides or EverythingPark lacks an
 * upstream entry. The zoo park (Duckweed Common) starts with the zoo carousel, which open mode builds since M22a
 * (D-3207), so its New Ride shows the Family (gentle) rides tab and no other ride tab (D-3222).
 */

#include "../UiContext.h"
#include "../UiStringIds.h"
#include "../input/ShortcutIds.h"
#include "../input/ShortcutManager.h"
#include "../interface/Dropdown.h"
#include "../zoo/ZooUiStringIds.h"
#include "ZooUiShowcaseTour.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/Input.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/RideCreateAction.h>
#include <openrct2/config/Config.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/RideObject.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/ride/RideManager.hpp>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/scenes/SceneManager.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/windows/Intent.h>
#include <openrct2/zoo/ZooPark.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 20;
        // A park load or the title sequence's first park, then a few frames.
        constexpr uint32_t kSceneTicks = 150;
        constexpr const char* kEverythingParkEnv = "ZOO_UI_SHOWCASE_EVERYTHING_PARK";
        constexpr const char* kEverythingParkDefault = "test/tests/testdata/parks/EverythingPark.park";
        // A stall object to build when the zoo park has no stall to open.
        constexpr std::string_view kStallObject = "rct2.ride.burgb";

        // Widget indices of upstream windows the walk presses (Research.cpp, EditorScenarioOptions.cpp).
        constexpr WidgetIndex kResearchFundingTab = 5;
        constexpr WidgetIndex kScenarioObjectiveTab = 4;
        constexpr WidgetIndex kScenarioObjectiveDropdown = 12;
        // EditorScenarioOptions.cpp: dropdown values from here up are module objective options.
        constexpr uint32_t kModuleObjectiveOptionBase = 0x100;

        constexpr std::array<StringId, 4> kHiddenRideTabTips = {
            STR_TRANSPORT_RIDES_TIP, STR_ROLLER_COASTERS_TIP, STR_THRILL_RIDES_TIP, STR_WATER_RIDES_TIP,
        };
        // The zoo park's starting carousel is a family ride (D-2809, D-3207).
        constexpr StringId kZooFamilyTabTip = STR_GENTLE_RIDES_TIP;
        constexpr std::array<StringId, 7> kAllNewRideTabTips = {
            STR_TRANSPORT_RIDES_TIP, STR_GENTLE_RIDES_TIP,  STR_ROLLER_COASTERS_TIP,          STR_THRILL_RIDES_TIP,
            STR_WATER_RIDES_TIP,     STR_SHOPS_STALLS_TIP, STR_RESEARCH_AND_DEVELOPMENT_TIP,
        };
        constexpr std::array<StringId, 5> kRideResearchTips = {
            STR_RESEARCH_NEW_TRANSPORT_RIDES_TIP, STR_RESEARCH_NEW_GENTLE_RIDES_TIP, STR_RESEARCH_NEW_ROLLER_COASTERS_TIP,
            STR_RESEARCH_NEW_THRILL_RIDES_TIP,    STR_RESEARCH_NEW_WATER_RIDES_TIP,
        };

        bool IsValidString(StringId id)
        {
            return id != kStringIdNone && id != kStringIdEmpty;
        }

        std::string Text(StringId id)
        {
            return IsValidString(id) ? std::string(LanguageGetString(id)) : std::string();
        }

        std::optional<WidgetIndex> FindVisibleByTooltip(const WindowBase& w, StringId tooltip)
        {
            for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w.widgets.size()); i++)
            {
                if (w.widgets[i].tooltip == tooltip && w.widgets[i].isVisible())
                    return i;
            }
            return std::nullopt;
        }

        json_t VisibleWidgets(const WindowBase& w)
        {
            auto widgets = json_t::array();
            for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w.widgets.size()); i++)
            {
                const auto& widget = w.widgets[i];
                if (!widget.isVisible() || widget.type == WidgetType::empty)
                    continue;
                json_t row = { { "index", i }, { "type", static_cast<int32_t>(widget.type) } };
                if (IsValidString(widget.tooltip))
                    row["tooltip"] = Text(widget.tooltip);
                if (widgetIsDisabled(w, i))
                    row["disabled"] = true;
                widgets.push_back(std::move(row));
            }
            return widgets;
        }

        json_t DropdownRows()
        {
            auto rows = json_t::array();
            for (int32_t i = 0; i < gDropdown.numItems; i++)
            {
                const auto& item = gDropdown.items[i];
                if (item.isSeparator())
                    continue;
                rows.push_back({ { "text", std::string(item.text) }, { "value", item.value } });
            }
            return rows;
        }

        std::vector<std::string> DropdownTexts()
        {
            std::vector<std::string> texts;
            for (int32_t i = 0; i < gDropdown.numItems; i++)
                texts.emplace_back(gDropdown.items[i].text);
            return texts;
        }

        WindowBase* Find(WindowClass cls)
        {
            return GetWindowManager()->FindByClass(cls);
        }

        void CloseTourWindows()
        {
            auto* windowMgr = GetWindowManager();
            for (auto cls : { WindowClass::dropdown, WindowClass::constructRide, WindowClass::ride, WindowClass::research,
                              WindowClass::staffList, WindowClass::editorScenarioOptions, WindowClass::error,
                              WindowClass::changelog })
                windowMgr->CloseByClass(cls);
        }

        // Presses a dropdown button as a click would: the input handler keeps a dropdown open only while the widget
        // that opened it is the pressed widget.
        void PressDropdownButton(WindowBase& w, WidgetIndex widgetIndex)
        {
            gPressedWidget = WidgetRef{ w.classification, w.number, widgetIndex };
            w.onMouseDown(widgetIndex);
        }

        // A shop the zoo park can open a ride window on: an existing one, or a new stall built as a player would.
        std::optional<RideId> FindOrCreateStall()
        {
            auto& gameState = getGameState();
            for (const auto& ride : RideManager(gameState))
            {
                if (ride.getRideTypeDescriptor().flags.has(RtdFlag::isShopOrFacility))
                    return ride.id;
            }
            auto& objectManager = GetContext()->GetObjectManager();
            if (objectManager.LoadObject(kStallObject) == nullptr)
                return std::nullopt;
            const auto entryIndex = objectManager.GetLoadedObjectEntryIndex(kStallObject);
            const auto* entry = GetRideEntryByIndex(entryIndex);
            if (entry == nullptr)
                return std::nullopt;
            const GameActions::RideCreateAction create(
                entry->GetFirstNonNullRideType(), entryIndex, 0, 0, 0, RideInspection::every30Minutes);
            const bool wasInUpdateCode = gInUpdateCode;
            gInUpdateCode = true; // run now rather than queue it for the next tick
            const auto result = GameActions::Execute(&create, gameState);
            gInUpdateCode = wasInUpdateCode;
            if (result.error != GameActions::Status::ok)
                return std::nullopt;
            return result.getData<RideId>();
        }

        class M8Tour final : public ITour
        {
        public:
            explicit M8Tour(std::filesystem::path outDir)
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
                if (_next < _steps.size())
                    _steps[_next++]();
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            size_t _next{};
            uint32_t _wait{ 60 };
            json_t _walk = json_t::array();
            std::vector<std::string> _violations;

            void settle(uint32_t ticks = kSettleTicks)
            {
                Drawing::GfxInvalidateScreen();
                _wait = ticks;
            }

            void violation(const std::string& step, const std::string& text)
            {
                _violations.push_back(step + ": " + text);
                Log("VIOLATION " + step + ": " + text);
            }

            // Records `window` (and the open dropdown, if any) as one step of the walk, then screenshots it.
            void record(const std::string& step, WindowClass cls, bool withDropdown = false)
            {
                json_t entry = { { "step", step },
                                 { "park", getGameState().park.name },
                                 { "zooPark", Zoo::IsZooPark() },
                                 { "ridesHidden", Sim::RidesHidden(getGameState()) } };
                if (auto* w = Find(cls); w != nullptr)
                    entry["widgets"] = VisibleWidgets(*w);
                else
                    entry["missingWindow"] = true;
                if (withDropdown)
                    entry["dropdown"] = DropdownRows();
                _walk.push_back(std::move(entry));
                SaveScreenshot(_outDir, "m8-" + step + ".png");
            }

            void buildSteps()
            {
                _steps = {
                    [this] { settle(); },
                    [this] { record("zoo-main", WindowClass::topToolbar); },
                    [this] { checkToolbar("zoo-main", true); },
                    [this] { openNewRideFromToolbar(); },
                    [this] { record("zoo-new-ride", WindowClass::constructRide); },
                    [this] { checkNewRideTabs("zoo-new-ride", true); },
                    [this] { openNewRideWithShortcut(); },
                    [this] { record("zoo-new-ride-f5", WindowClass::constructRide); },
                    [this] { checkNewRideTabs("zoo-new-ride-f5", true); },
                    [this] { openStallWindow(); },
                    [this] { record("zoo-stall", WindowClass::ride); },
                    [this] { openResearchFunding(); },
                    [this] { record("zoo-research", WindowClass::research); },
                    [this] { checkResearch("zoo-research"); },
                    [this] { openStaffList(); },
                    [this] { record("zoo-staff", WindowClass::staffList); },
                    [this] { checkStaff("zoo-staff"); },
                    [this] { openObjectiveDropdown(); },
                    [this] { record("zoo-objectives", WindowClass::editorScenarioOptions, true); },
                    [this] { checkObjectives("zoo-objectives"); },
                    [this] { openTitle(); },
                    [this] {
                        CloseTourWindows(); // a fresh user folder opens the changelog on the first title
                        settle();
                    },
                    [this] { record("title", WindowClass::titleMenu); },
                    [this] { openTitleToolbox(); },
                    [this] { record("title-toolbox", WindowClass::titleMenu, true); },
                    [this] { checkTitleToolbox("title-toolbox"); },
                    [this] { openEverythingPark(); },
                    [this] { record("everything-main", WindowClass::topToolbar); },
                    [this] { checkToolbar("everything-main", false); },
                    [this] { openNewRideFromToolbar(); },
                    [this] { record("everything-new-ride", WindowClass::constructRide); },
                    [this] { checkNewRideTabs("everything-new-ride", false); },
                    [this] { finish(); },
                };
            }

            // ---- actions ----

            void openNewRideFromToolbar()
            {
                CloseTourWindows();
                auto* toolbar = Find(WindowClass::topToolbar);
                const auto button = toolbar != nullptr ? FindVisibleByTooltip(*toolbar, STR_BUILD_RIDE_TIP) : std::nullopt;
                if (button.has_value())
                    toolbar->onMouseUp(*button); // the toolbar's Construct ride button
                else
                    Log("no Construct ride button on the toolbar");
                settle();
            }

            void openNewRideWithShortcut()
            {
                CloseTourWindows();
                auto& shortcuts = GetShortcutManager().shortcuts;
                if (auto it = shortcuts.find(ShortcutId::kInterfaceOpenNewRide); it != shortcuts.end())
                    it->second.action(); // F5
                settle();
            }

            void openStallWindow()
            {
                CloseTourWindows();
                const auto stall = FindOrCreateStall();
                if (!stall.has_value())
                {
                    Log("no stall to open (no shop ride and " + std::string(kStallObject) + " did not load)");
                    settle();
                    return;
                }
                auto intent = Intent(WindowClass::ride);
                intent.PutExtra(INTENT_EXTRA_RIDE_ID, stall->ToUnderlying());
                ContextOpenIntent(&intent);
                settle();
            }

            void openResearchFunding()
            {
                CloseTourWindows();
                if (auto* w = ContextOpenWindow(WindowClass::research); w != nullptr)
                    w->onMouseUp(kResearchFundingTab);
                settle();
            }

            void openStaffList()
            {
                CloseTourWindows();
                ContextOpenWindow(WindowClass::staffList);
                settle();
            }

            void openObjectiveDropdown()
            {
                CloseTourWindows();
                if (auto* w = ContextOpenWindow(WindowClass::editorScenarioOptions); w != nullptr)
                {
                    w->onMouseUp(kScenarioObjectiveTab);
                    w->onPrepareDraw();
                    PressDropdownButton(*w, kScenarioObjectiveDropdown);
                }
                settle();
            }

            void openTitle()
            {
                CloseTourWindows();
                auto* sceneManager = GetContext()->GetSceneManager();
                sceneManager->setActiveScene(sceneManager->getTitleScene());
                settle(kSceneTicks);
            }

            void openTitleToolbox()
            {
                auto* menu = Find(WindowClass::titleMenu);
                const auto button = menu != nullptr ? FindVisibleByTooltip(*menu, STR_GAME_TOOLS_TIP) : std::nullopt;
                if (button.has_value())
                    PressDropdownButton(*menu, *button);
                else
                    Log("no toolbox button on the title menu");
                settle();
            }

            void openEverythingPark()
            {
                GetWindowManager()->CloseByClass(WindowClass::dropdown);
                const char* path = std::getenv(kEverythingParkEnv);
                const std::string park = path != nullptr && *path != '\0' ? path : kEverythingParkDefault;
                if (!GetContext()->LoadParkFromFile(park))
                    violation("everything-main", "could not load " + park);
                settle(kSceneTicks);
            }

            // ---- checks (B4) ----

            void checkToolbar(const std::string& step, bool zooPark)
            {
                auto* toolbar = Find(WindowClass::topToolbar);
                if (toolbar == nullptr)
                {
                    violation(step, "no toolbar");
                    return;
                }
                const bool zooButton = FindVisibleByTooltip(*toolbar, STR_ZOO_TOOLBAR_TIP).has_value();
                if (zooButton != zooPark)
                    violation(step, zooPark ? "zoo button missing" : "zoo button shown outside a zoo");
                if (!zooPark && !FindVisibleByTooltip(*toolbar, STR_BUILD_RIDE_TIP).has_value())
                    violation(step, "Construct ride button missing");
            }

            void checkNewRideTabs(const std::string& step, bool zooPark)
            {
                auto* w = Find(WindowClass::constructRide);
                if (w == nullptr)
                {
                    violation(step, "New Ride did not open");
                    return;
                }
                if (zooPark)
                {
                    for (const auto tip : kHiddenRideTabTips)
                    {
                        if (FindVisibleByTooltip(*w, tip).has_value())
                            violation(step, "ride tab shown: " + Text(tip));
                    }
                    if (!FindVisibleByTooltip(*w, kZooFamilyTabTip).has_value())
                        violation(step, "the starting carousel's tab is missing: " + Text(kZooFamilyTabTip));
                    return;
                }
                for (const auto tip : kAllNewRideTabTips)
                {
                    if (!FindVisibleByTooltip(*w, tip).has_value())
                        violation(step, "tab missing: " + Text(tip));
                }
            }

            void checkResearch(const std::string& step)
            {
                auto* w = Find(WindowClass::research);
                if (w == nullptr)
                {
                    violation(step, "Research did not open");
                    return;
                }
                for (const auto tip : kRideResearchTips)
                {
                    if (FindVisibleByTooltip(*w, tip).has_value())
                        violation(step, "ride research shown: " + Text(tip));
                }
            }

            void checkStaff(const std::string& step)
            {
                auto* w = Find(WindowClass::staffList);
                if (w == nullptr)
                {
                    violation(step, "Staff did not open");
                    return;
                }
                const auto& gameState = getGameState();
                const bool mechanicNeeded = Sim::IsStaffHireable(StaffType::mechanic, Sim::RidesHidden(gameState), gameState);
                if (!mechanicNeeded && FindVisibleByTooltip(*w, STR_STAFF_MECHANICS_TAB_TIP).has_value())
                    violation(step, "mechanics tab shown with no ride that can break down");
            }

            void checkObjectives(const std::string& step)
            {
                if (Find(WindowClass::dropdown) == nullptr)
                {
                    violation(step, "objective dropdown did not open");
                    return;
                }
                bool hasModuleOption = false;
                for (int32_t i = 0; i < gDropdown.numItems; i++)
                {
                    const auto value = gDropdown.items[i].value;
                    if (value >= kModuleObjectiveOptionBase)
                    {
                        hasModuleOption = true;
                        continue;
                    }
                    if (Sim::IsRideObjective(static_cast<Scenario::ObjectiveType>(value)))
                        violation(step, std::string("ride objective offered: ") + gDropdown.items[i].text);
                }
                if (!hasModuleOption)
                    violation(step, "no zoo objective offered");
            }

            void checkTitleToolbox(const std::string& step)
            {
                const auto rows = DropdownTexts();
                if (Find(WindowClass::dropdown) == nullptr || rows.empty())
                {
                    violation(step, "toolbox did not open");
                    return;
                }
                for (const auto tool : { STR_ROLLER_COASTER_DESIGNER, STR_TRACK_DESIGNS_MANAGER })
                {
                    if (std::find(rows.begin(), rows.end(), Text(tool)) != rows.end())
                        violation(step, "track tool offered: " + Text(tool));
                }
            }

            void finish()
            {
                const json_t report = { { "steps", _walk },
                                        { "titleSequence", Config::Get().interface.currentTitleSequencePreset },
                                        { "violations", _violations } };
                const auto path = _outDir / "walk.json";
                std::ofstream(path) << report.dump(2) << '\n';
                Log("wrote " + path.string() + " (" + std::to_string(_violations.size()) + " violations)");
                if (!_violations.empty())
                {
                    // A developer tool's verdict: no orderly shutdown, so the exit code survives.
                    std::fflush(nullptr);
                    std::_Exit(2);
                }
                Log("done");
                QuitShowcase();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM8Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M8Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
