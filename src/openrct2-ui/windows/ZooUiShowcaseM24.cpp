/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M24 aquarium tour: start the game on the m10 base park (m1-control, see BUILD.md) with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=m24, in RCT2 mode (D-3226). It
 *  - removes every guest and closes the park, then builds an aquarium (a 3x3 walk-in ride) south of a footpath, its
 *    entrance and exit on the path side, with the four tank species researched and money on;
 *  - adds the four tanks (reef, jellyfish, octopus den, shark tunnel) and stocks them through the game actions;
 *  - opens the ride window on its Tanks page and captures it (`m24-tanks.png`), then selects the jellyfish tank and
 *    adds a moon jelly with the page's own + button (`m24-tanks-jelly.png`), checking the stock rose by one;
 *  - writes m24.json with the page's text, the stills and every violation.
 * It exits 2 on any violation: a failed build, a missing tab, a page that shows the wrong tanks, or a + that did nothing.
 */

#include "Windows.h"
#include "ZooAquariumTanks.h"
#include "ZooUiShowcaseTour.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/SpriteAudit.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Track.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumState.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 20;
        constexpr uint32_t kViewSettleTicks = 40;
        constexpr money64 kParkCash = 1000000;

        constexpr std::string_view kAquarium = "zoo.ride.aquarium";
        constexpr std::string_view kClownfish = "zoo.animal.clownfish";
        constexpr std::string_view kMoonJelly = "zoo.animal.moon_jelly";
        constexpr std::string_view kOctopus = "zoo.animal.giant_pacific_octopus";
        constexpr std::string_view kShark = "zoo.animal.blacktip_reef_shark";
        constexpr std::array<std::string_view, 4> kTankSpecies = { kClownfish, kMoonJelly, kOctopus, kShark };

        struct TankPlan
        {
            Zoo::TankKind kind;
            std::string_view species;
            int16_t count;
        };
        // In the order the tanks are added; the page lists them in this order.
        constexpr std::array<TankPlan, 4> kTanks = { {
            { Zoo::TankKind::reef, kClownfish, 6 },
            { Zoo::TankKind::jellyfish, kMoonJelly, 3 },
            { Zoo::TankKind::octopusDen, kOctopus, 1 },
            { Zoo::TankKind::sharkTunnel, kShark, 1 },
        } };
        constexpr uint8_t kJellyTank = 1;

        // The m1 parks own every tile but the spawn's; their path loop and pen fill x 10..16, y 13..19. The aquarium
        // covers (21..23, 22..24), south of a footpath along y = 20, its entrance and exit on y = 21.
        constexpr int32_t kPathY = 20;
        constexpr TileCoordsXY kPathFrom{ 18, kPathY };
        constexpr TileCoordsXY kPathTo{ 27, kPathY };
        constexpr TileCoordsXY kCentre{ 22, 23 };
        constexpr TileCoordsXY kEntrance{ 21, 21 };
        constexpr TileCoordsXY kExit{ 23, 21 };

        class M24Tour final : public ITour
        {
        public:
            explicit M24Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                std::filesystem::create_directories(_outDir);
                _steps.push_back([this] { clearGuests(); });
                _steps.push_back([this] { build(); });
                _steps.push_back([this] { view(0, 0); });
                _steps.push_back([this] { still("m24-built.png"); });
                _steps.push_back([this] { openTanks(); });
                _steps.push_back([this] { captureTanks("m24-tanks.png", "tanks"); });
                _steps.push_back([this] { selectJellyTank(); });
                _steps.push_back([this] { addJelly(); });
                _steps.push_back([this] { checkJelly(); });
                _steps.push_back([this] { captureTanks("m24-tanks-jelly.png", "tanks-jelly"); });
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
                {
                    const auto run = _steps[_next++];
                    run();
                }
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            size_t _next{};
            uint32_t _wait{ 60 };
            std::vector<std::string> _violations;
            std::vector<std::string> _staged;
            json_t _stills = json_t::array();
            json_t _pages = json_t::object();
            RideId _ride{ RideId::GetNull() };
            ZooTanks::PageState _shown{};
            int16_t _jelliesBefore{};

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

            void stage(const std::string& what)
            {
                _staged.push_back(what);
                Log("staged " + what);
            }

            void abort()
            {
                _next = _steps.size() - 1; // straight to finish
            }

            void clearGuests()
            {
                std::vector<Guest*> guests;
                for (auto* g : EntityList<Guest>())
                    guests.push_back(g);
                for (auto* g : guests)
                    PeepEntityRemove(g);
                getGameState().park.flags.unset(ParkFlag::parkOpen);
                stage("removed " + std::to_string(guests.size()) + " guests and closed the park");
                settle();
            }

            // The aquarium as a player would build it (no charge, research ignored), as ZooAquariumFixture builds it,
            // then its four tanks and their stock through the game actions, with money on.
            void build()
            {
                auto& gameState = getGameState();
                gameState.park.flags.set(ParkFlag::noMoney);
                gameState.cheats.ignoreResearchStatus = true;
                const auto groundZ = TileElementHeight(kCentre.toCoordsXY());
                Zoo::ScriptedParkBuilder builder(gameState, *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                builder.pathLine(kPathFrom, kPathTo)
                    .ride(kAquarium)
                    .track(TrackElemType::flatTrack3x3, kCentre, 0, groundZ)
                    .rideEntrance(kEntrance)
                    .rideExit(kExit)
                    .openRide(0)
                    .researchAnimals(kTankSpecies, {});
                for (const auto& tank : kTanks)
                    builder.aquariumTank(tank.kind);
                for (uint8_t i = 0; i < kTanks.size(); i++)
                    builder.stockTank(i, kTanks[i].species, kTanks[i].count);
                const auto result = builder.finish();
                gameState.cheats.ignoreResearchStatus = false;
                gameState.park.flags.unset(ParkFlag::noMoney);
                gameState.park.cash = std::max(gameState.park.cash, kParkCash);
                if (!result.success || result.rides.empty())
                {
                    violation("build", result.success ? "no ride built" : result.error);
                    abort();
                    return;
                }
                _ride = result.rides.front();
                const auto* record = Zoo::GetZooState(gameState).aquariums.find(_ride);
                if (record == nullptr || record->tanks.size() != kTanks.size())
                    violation("build", "the aquarium does not have its four tanks");
                stage("an aquarium with four stocked tanks at " + std::to_string(kCentre.x) + "," + std::to_string(kCentre.y)
                      + ", ground z " + std::to_string(groundZ));
                settle();
            }

            void view(uint8_t rotation, int8_t zoom)
            {
                if (auto* main = WindowGetMain(); main != nullptr && main->viewport != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ zoom }, false);
                    for (uint8_t turns = 0; turns < 4 && main->viewport->rotation != rotation; turns++)
                        ViewportRotateSingle(main, 1);
                    if (main->viewport->rotation != rotation)
                        violation("view", "could not turn the camera to rotation " + std::to_string(rotation));
                    const auto at = kCentre.toCoordsXY() + CoordsXY{ 16, 16 };
                    WindowScrollToLocation(*main, { at, TileElementHeight(at) });
                }
                settle(kViewSettleTicks);
            }

            void still(const std::string& file)
            {
                SaveScreenshot(_outDir, file);
                json_t s = { { "file", file }, { "tick", getGameState().currentTicks } };
                if (auto* main = WindowGetMain(); main != nullptr && main->viewport != nullptr)
                {
                    s["rotation"] = main->viewport->rotation;
                    s["zoom"] = static_cast<int>(static_cast<int8_t>(main->viewport->zoom));
                }
                _stills.push_back(std::move(s));
                settle(2);
            }

            WindowBase* rideWindow() const
            {
                return GetWindowManager()->FindByNumber(WindowClass::ride, _ride.ToUnderlying());
            }

            // The index of the `nth` widget of `w` whose tooltip is `tip`.
            static std::optional<WidgetIndex> WidgetWithTip(const WindowBase& w, StringId tip, size_t nth = 0)
            {
                for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w.widgets.size()); i++)
                {
                    if (w.widgets[i].tooltip == tip && nth-- == 0)
                        return i;
                }
                return std::nullopt;
            }

            bool press(StringId tip, size_t nth, const std::string& what)
            {
                auto* w = rideWindow();
                const auto widget = w == nullptr ? std::nullopt : WidgetWithTip(*w, tip, nth);
                if (!widget)
                {
                    violation(what, "no such widget on the ride window");
                    return false;
                }
                if (widgetIsDisabled(*w, *widget))
                {
                    violation(what, "the widget is disabled");
                    return false;
                }
                w->onMouseUp(*widget);
                return true;
            }

            void openTanks()
            {
                GetWindowManager()->CloseAll();
                const auto* ride = GetRide(_ride);
                if (ride == nullptr || RideMainOpen(*ride) == nullptr)
                {
                    violation("tanks", "the ride window did not open");
                    abort();
                    return;
                }
                if (!press(STR_ZOO_TANKS_TAB_TIP, 0, "tanks tab"))
                {
                    abort();
                    return;
                }
                if (auto* w = rideWindow(); w != nullptr)
                {
                    if (const auto problem = TabsProblem(*w))
                        violation("tanks tab", *problem);
                }
                stage("opened the ride window on its Tanks page");
                settle();
            }

            void captureTanks(const std::string& file, const std::string& key)
            {
                auto* w = rideWindow();
                if (w == nullptr)
                    violation(file, "the ride window closed");
                else
                {
                    LogWindowRect(*w, file);
                    if (w->windowPos.x < 0 || w->windowPos.y < 0 || w->windowPos.x + w->width > ContextGetWidth()
                        || w->windowPos.y + w->height > ContextGetHeight())
                        violation(file, "the ride window runs off the screen");
                }
                const auto text = ZooTanks::PageText(_ride, _shown);
                _pages[key] = text;
                for (const auto& line : text)
                    Log("  " + line);
                // one line per tank, the stock header, one per tank species, the footer
                if (text.size() != kTanks.size() + 1 + kTankSpecies.size() + 1)
                    violation(file, "the page shows " + std::to_string(text.size()) + " lines");
                still(file);
            }

            int16_t jellies() const
            {
                const auto* record = Zoo::GetZooState(getGameState()).aquariums.find(_ride);
                if (record == nullptr || record->tanks.size() <= kJellyTank)
                    return -1;
                const auto index = GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(kMoonJelly);
                int16_t count = 0;
                for (const auto& stock : record->tanks[kJellyTank].stock)
                    count += stock.species == index ? stock.count : 0;
                return count;
            }

            void selectJellyTank()
            {
                if (press(STR_ZOO_TANK_ROW_TIP, kJellyTank, "select jellyfish tank"))
                    _shown.selectedTank = kJellyTank;
                settle(4);
            }

            // The + of the moon jelly's stock line: species lines follow the loaded tank species' order, so find it from
            // the page's own text.
            void addJelly()
            {
                _jelliesBefore = jellies();
                const auto text = ZooTanks::PageText(_ride, _shown);
                const auto header = kTanks.size();
                std::optional<size_t> line;
                for (size_t i = header + 1; i < text.size() - 1 && !line; i++)
                {
                    if (text[i].find("jelly") != std::string::npos || text[i].find("Jelly") != std::string::npos)
                        line = i - header - 1;
                }
                if (!line)
                {
                    violation("add jelly", "no moon jelly line on the jellyfish tank's stock list");
                    return;
                }
                press(STR_ZOO_TANK_STOCK_ADD_TIP, *line, "add jelly");
                settle(4);
            }

            void checkJelly()
            {
                const auto after = jellies();
                if (after != _jelliesBefore + 1)
                    violation("add jelly", "moon jellies went from " + std::to_string(_jelliesBefore) + " to "
                                  + std::to_string(after));
                stage("the page's + took the jellyfish tank from " + std::to_string(_jelliesBefore) + " to "
                      + std::to_string(after) + " moon jellies");
                settle();
            }

            void finish()
            {
                const json_t out = { { "stills", _stills },
                                     { "staged", _staged },
                                     { "pages", _pages },
                                     { "violations", _violations } };
                std::ofstream(_outDir / "m24.json") << out.dump() << '\n';
                Log("wrote m24.json (" + std::to_string(_violations.size()) + " violations)");
                if (!_violations.empty())
                {
                    SpriteAudit::Flush();
                    std::fflush(nullptr);
                    std::_Exit(2);
                }
                Log("done");
                QuitShowcase();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM24Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M24Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
