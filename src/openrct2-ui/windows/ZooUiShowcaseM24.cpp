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
 *  - photographs the house in every rotation at zooms 0-2 (`m24-house-r<r>-z<z>.png`, M24c);
 *  - opens the ride window on its Tanks page and captures it (`m24-tanks.png`), then selects the jellyfish tank and
 *    adds a moon jelly with the page's own + button (`m24-tanks-jelly.png`), checking the stock rose by one;
 *  - pauses the game and from then on runs it one tick per tour tick, sampling every scripted peep each tick:
 *    - six scripted guests (with cash) walk in; one is caught "Watching the jellyfish" in its guest window
 *      (`m24-guest-jelly.png`); all six come out of the exit and donate (`m24-guests-out.png`);
 *    - 20 days pass with no keeper (staged through the aquarium's own day pass, RunAquariumDay): welfare falls, the
 *      Tanks page shows the low bars (`m24-neglect.png`), and a seventh guest leaves unhappy about the animals
 *      (`m24-thought.png`);
 *    - a zookeeper on the path by the entrance goes in, services every tank and comes out (`m24-serviced.png`);
 *    - the finances window's Donations row (`m24-finances.png`);
 *  - writes m24.json with the page's text, the stills, every peep's per-tick trace and every violation.
 * Traces keep the M24 rules (AquariumTrace.h): at most a tile a tick while visible; a guest hidden only while on the
 * aquarium, vanishing on the building and back on the exit tile, never for less than a visit; the keeper hidden only
 * while servicing tanks, from and back to its service tile. It exits 2 on any violation.
 */

#include "Windows.h"
#include "ZooAquariumTanks.h"
#include "ZooUiShowcaseTour.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/peep/StaffHireNewAction.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/SpriteAudit.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/management/Finance.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/peep/PeepActionFormat.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Track.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumCare.h>
#include <openrct2/zoo/aquarium/AquariumRide.h>
#include <openrct2/zoo/aquarium/AquariumRules.h>
#include <openrct2/zoo/aquarium/AquariumState.h>
#include <openrct2/zoo/harness/AquariumTrace.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/staff/ZookeeperBehaviour.h>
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
            Zoo::DisplayKind kind;
            std::string_view species;
            int16_t count;
        };
        // In the order the tanks are added; the page lists them in this order.
        constexpr std::array<TankPlan, 4> kTanks = { {
            { Zoo::DisplayKind::reef, kClownfish, 6 },
            { Zoo::DisplayKind::jellyfish, kMoonJelly, 3 },
            { Zoo::DisplayKind::octopusDen, kOctopus, 1 },
            { Zoo::DisplayKind::sharkTunnel, kShark, 1 },
        } };
        constexpr uint8_t kJellyTank = 1;

        // M26 capture gate: ZOO_M24_THEME=<theme> builds that theme's house instead of the aquarium, with these displays,
        // photographs it and its Displays page, and stops. An empty species is an empty display.
        struct ThemeHouse
        {
            std::string_view theme;
            std::string_view house;
            std::array<TankPlan, 3> displays;
            size_t count;
        };
        constexpr std::array<ThemeHouse, 5> kThemeHouses = { {
            { "bird", "zoo.ride.house_bird", { { { Zoo::DisplayKind::aviaryRoom, "zoo.animal.scarlet_macaw", 2 },
                                                 { Zoo::DisplayKind::habitatCase, "zoo.animal.humboldt_penguin", 2 }, {} } }, 2 },
            { "reptile", "zoo.ride.house_reptile", { { { Zoo::DisplayKind::terrarium, "zoo.animal.giant_tortoise", 2 },
                                                        { Zoo::DisplayKind::terrarium, "zoo.animal.nile_crocodile", 1 }, {} } }, 2 },
            { "nocturnal", "zoo.ride.house_nocturnal", { { { Zoo::DisplayKind::nocturnalCase, "", 0 }, {}, {} } }, 1 },
            { "small_mammal", "zoo.ride.house_small_mammal", { { { Zoo::DisplayKind::habitatCase, "zoo.animal.ring_tailed_lemur", 2 },
                                                                   {}, {} } }, 1 },
            { "jungle", "zoo.ride.house_jungle", { { { Zoo::DisplayKind::habitatCase, "zoo.animal.gorilla", 1 },
                                                      { Zoo::DisplayKind::terrarium, "zoo.animal.nile_crocodile", 1 },
                                                      { Zoo::DisplayKind::aviaryRoom, "zoo.animal.scarlet_macaw", 1 } } }, 3 },
        } };

        // The m1 parks own every tile but the spawn's; their path loop and pen fill x 10..16, y 13..19. The aquarium
        // covers (21..23, 22..24), south of a footpath along y = 20, its entrance and exit on y = 21.
        constexpr int32_t kPathY = 20;
        constexpr TileCoordsXY kPathFrom{ 18, kPathY };
        constexpr TileCoordsXY kPathTo{ 27, kPathY };
        constexpr TileCoordsXY kCentre{ 22, 23 };
        constexpr TileCoordsXY kEntrance{ 21, 21 };
        constexpr TileCoordsXY kExit{ 23, 21 };
        // The keeper goes in and comes out on the path tile before the entrance (D-3409).
        constexpr TileCoordsXY kServiceTile{ kEntrance.x, kPathY };

        constexpr uint8_t kRotations = 4;
        constexpr int8_t kGalleryZooms = 3;
        constexpr uint32_t kGuests = 6;
        constexpr uint32_t kNeglectDays = 20;
        // Leg limits: a batch visit with four tanks is under 2,000 ticks; a guest walks the path in a few hundred.
        constexpr uint32_t kVisitLimit = 12000;
        constexpr uint32_t kServiceLimit = 8000;
        constexpr std::string_view kWatchingJellyfish = "Watching the jellyfish";

        class M24Tour final : public ITour
        {
        public:
            explicit M24Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                std::filesystem::create_directories(_outDir);
                _plan.assign(kTanks.begin(), kTanks.end());
                _species.assign(kTankSpecies.begin(), kTankSpecies.end());
                // M27 capture gate: ZOO_M27_HOUSE=<species id> opens the Displays page of the house the loaded park stocks that
                // species in (a replica house, not a fresh build) and photographs it as m27-<ZOO_M27_NAME>-displays.png.
                if (const char* species = std::getenv("ZOO_M27_HOUSE"); species != nullptr && species[0] != '\0')
                {
                    const char* name = std::getenv("ZOO_M27_NAME");
                    _theme = "m27";
                    _replicaSpecies = species;
                    const std::string file = std::string("m27-") + (name != nullptr && name[0] != '\0' ? name : "house")
                        + "-displays.png";
                    _steps.push_back([this] { findReplicaHouse(); });
                    _steps.push_back([this] { openTanks(); });
                    // ZOO_M27_PAGE=<n> presses the species list's next-page button n times first (M27 paging).
                    const char* pages = std::getenv("ZOO_M27_PAGE");
                    const int pageCount = pages != nullptr ? std::atoi(pages) : 0;
                    for (int i = 0; i < pageCount; i++)
                        _steps.push_back([this] { nextSpeciesPage(); });
                    _steps.push_back([this, file] { captureTanks(file, "displays"); });
                    _steps.push_back([this] { finish(); });
                    return;
                }
                if (const char* theme = std::getenv("ZOO_M24_THEME"); theme != nullptr && theme[0] != '\0')
                {
                    const auto it = std::find_if(
                        kThemeHouses.begin(), kThemeHouses.end(), [&](const ThemeHouse& t) { return t.theme == theme; });
                    if (it == kThemeHouses.end())
                    {
                        std::fprintf(stderr, "ZOO_M24_THEME: unknown theme %s\n", theme);
                        std::exit(2);
                    }
                    _theme = std::string(it->theme);
                    _house = it->house;
                    _plan.assign(it->displays.begin(), it->displays.begin() + static_cast<std::ptrdiff_t>(it->count));
                    _species.clear();
                    for (const auto& plan : _plan)
                    {
                        if (!plan.species.empty())
                            _species.push_back(plan.species);
                    }
                }
                _steps.push_back([this] { clearGuests(); });
                _steps.push_back([this] { build(); });
                _steps.push_back([this] { view(0, 0); });
                if (!_theme.empty())
                {
                    _steps.push_back([this] { still("m26-" + _theme + "-built.png"); });
                    _steps.push_back([this] { openTanks(); });
                    _steps.push_back([this] { captureTanks("m26-" + _theme + "-displays.png", "displays"); });
                    _steps.push_back([this] { finish(); });
                    return;
                }
                _steps.push_back([this] { still("m24-built.png"); });
                for (uint8_t r = 0; r < kRotations; r++)
                {
                    for (int8_t z = 0; z < kGalleryZooms; z++)
                    {
                        _steps.push_back([this, r, z] { view(r, z); });
                        _steps.push_back([this, r, z] {
                            still("m24-house-r" + std::to_string(r) + "-z" + std::to_string(z) + ".png");
                        });
                    }
                }
                _steps.push_back([this] { view(0, 0); });
                _steps.push_back([this] { openTanks(); });
                _steps.push_back([this] { captureTanks("m24-tanks.png", "tanks"); });
                _steps.push_back([this] { selectJellyTank(); });
                _steps.push_back([this] { addJelly(); });
                _steps.push_back([this] { checkJelly(); });
                _steps.push_back([this] { captureTanks("m24-tanks-jelly.png", "tanks-jelly"); });
                // guests
                _steps.push_back([this] { boardGuests(kGuests); });
                _steps.push_back([this] { waitForJellyfish(); });
                _steps.push_back([this] { openWatchingGuest(); });
                _steps.push_back([this] { captureWindow(WindowClass::peep, "m24-guest-jelly.png"); });
                _steps.push_back([this] { waitForVisits(); });
                _steps.push_back([this] { checkGuests(); });
                _steps.push_back([this] { still("m24-guests-out.png"); });
                // neglect
                _steps.push_back([this] { neglect(); });
                _steps.push_back([this] { openTanks(); });
                _steps.push_back([this] { captureTanks("m24-neglect.png", "neglect"); });
                _steps.push_back([this] { boardGuests(1); });
                _steps.push_back([this] { waitForVisits(); });
                _steps.push_back([this] { checkGuests(); });
                _steps.push_back([this] { waitForThought(); });
                _steps.push_back([this] { openThoughts(); });
                _steps.push_back([this] { captureWindow(WindowClass::peep, "m24-thought.png"); });
                // keeper
                _steps.push_back([this] { hireKeeper(); });
                _steps.push_back([this] { waitForService(); });
                _steps.push_back([this] { checkKeeper(); });
                _steps.push_back([this] { openTanks(); });
                _steps.push_back([this] { captureTanks("m24-serviced.png", "serviced"); });
                // money
                _steps.push_back([this] { openFinances(); });
                _steps.push_back([this] { captureWindow(WindowClass::finances, "m24-finances.png"); });
                _steps.push_back([this] { finish(); });
            }

            void tick() override
            {
                if (_wait > 0)
                {
                    _wait--;
                    return;
                }
                if (_active)
                {
                    if (_active())
                    {
                        _active = nullptr;
                        settle(2);
                    }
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
            std::string _theme;
            std::string _replicaSpecies; // set: the house of a loaded replica park that stocks it (M27)
            std::string _house{ kAquarium };
            std::vector<TankPlan> _plan;
            std::vector<std::string_view> _species;
            std::vector<std::function<void()>> _steps;
            std::function<bool()> _active; // a traced leg: runs one game tick per tour tick until it returns true
            size_t _next{};
            uint32_t _wait{ 60 };
            std::vector<std::string> _violations;
            std::vector<std::string> _staged;
            json_t _stills = json_t::array();
            json_t _pages = json_t::object();
            RideId _ride{ RideId::GetNull() };
            ZooTanks::PageState _shown{};
            int16_t _jelliesBefore{};
            // every scripted peep, guests first, with its per-tick trace (from the tick it was made)
            std::vector<EntityId> _guests;
            std::vector<Zoo::PeepTrace> _guestTraces;
            EntityId _keeper{ EntityId::GetNull() };
            Zoo::PeepTrace _keeperTrace;
            size_t _batchStart{};
            EntityId _watching{ EntityId::GetNull() };
            std::string _watchingText;
            json_t _legs = json_t::array();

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
                // the park's own keepers would service the tanks before the neglect leg could show it
                std::vector<Staff*> keepers;
                for (auto* s : EntityList<Staff>())
                {
                    if (s->assignedStaffType == StaffType::zookeeper)
                        keepers.push_back(s);
                }
                for (auto* s : keepers)
                    PeepEntityRemove(s);
                getGameState().park.flags.unset(ParkFlag::parkOpen);
                stage("removed " + std::to_string(guests.size()) + " guests and " + std::to_string(keepers.size())
                      + " zookeepers and closed the park");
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
                    .ride(_house)
                    .track(TrackElemType::flatTrack3x3, kCentre, 0, groundZ)
                    .rideEntrance(kEntrance)
                    .rideExit(kExit)
                    .openRide(0)
                    .researchAnimals(_species, {});
                for (const auto& tank : _plan)
                    builder.aquariumTank(tank.kind);
                for (size_t i = 0; i < _plan.size(); i++)
                {
                    if (!_plan[i].species.empty())
                        builder.stockTank(static_cast<uint8_t>(i), _plan[i].species, _plan[i].count);
                }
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
                if (record == nullptr || record->tanks.size() != _plan.size())
                    violation("build", "the aquarium does not have its four tanks");
                stage("an aquarium with four stocked tanks at " + std::to_string(kCentre.x) + "," + std::to_string(kCentre.y)
                      + ", ground z " + std::to_string(groundZ));
                settle();
            }

            // The house of the loaded park that stocks `_replicaSpecies` in one of its displays (M27 capture gate).
            void findReplicaHouse()
            {
                auto& gameState = getGameState();
                const auto index = GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(_replicaSpecies);
                for (const auto& record : Zoo::GetZooState(gameState).aquariums.aquariums)
                {
                    for (const auto& tank : record.tanks)
                    {
                        for (const auto& stock : tank.stock)
                        {
                            if (index != kObjectEntryIndexNull && stock.species == index)
                            {
                                _ride = record.ride;
                                stage("the house stocking " + _replicaSpecies + ": ride " + std::to_string(_ride.ToUnderlying()));
                                settle();
                                return;
                            }
                        }
                    }
                }
                violation("house", "no house in the park stocks " + _replicaSpecies);
                abort();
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
                _shown = {};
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

            void nextSpeciesPage()
            {
                if (press(STR_ZOO_TANK_PAGE_NEXT_TIP, 0, "next species page"))
                {
                    _shown.speciesPage++;
                    settle();
                }
                else
                    abort();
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
                if (_theme.empty() && text.size() != kTanks.size() + 1 + kTankSpecies.size() + 1)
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

            // ---- traced legs: the game paused, one tick per tour tick -------------------------------------------

            static void SetPaused(bool paused)
            {
                if (paused)
                    gGamePaused |= GAME_PAUSED_NORMAL;
                else
                    gGamePaused &= static_cast<uint8_t>(~GAME_PAUSED_NORMAL);
            }

            static json_t TraceJson(const Zoo::PeepTrace& trace)
            {
                json_t rows = json_t::array();
                for (const auto& s : trace)
                    rows.push_back({ s.tick, s.position.x, s.position.y, s.position.z, static_cast<int>(s.state) });
                return rows;
            }

            // One game tick, then a sample of every scripted peep still in the park.
            void step()
            {
                gameStateUpdateLogic();
                auto& gameState = getGameState();
                const auto now = gameState.currentTicks;
                for (size_t i = 0; i < _guests.size(); i++)
                {
                    if (const auto* g = gameState.entities.getEntity<Guest>(_guests[i]); g != nullptr)
                        _guestTraces[i].push_back(Zoo::SamplePeep(now, *g));
                }
                if (const auto* k = gameState.entities.getEntity<Staff>(_keeper); k != nullptr)
                    _keeperTrace.push_back(Zoo::SamplePeep(now, *k));
            }

            void leg(const std::string& name, uint32_t limit, std::function<bool()> done)
            {
                SetPaused(true);
                const auto start = getGameState().currentTicks;
                _active = [this, name, limit, done = std::move(done), start, ticks = uint32_t{}]() mutable {
                    if (done())
                    {
                        _legs.push_back({ { "leg", name }, { "ticks", ticks }, { "from", start } });
                        Log("leg " + name + " done after " + std::to_string(ticks) + " ticks");
                        return true;
                    }
                    if (ticks++ >= limit)
                    {
                        violation(name, "did not end within " + std::to_string(limit) + " ticks");
                        abort();
                        return true;
                    }
                    step();
                    return false;
                };
            }

            const Zoo::AquariumRecord* record() const
            {
                return Zoo::GetZooState(getGameState()).aquariums.find(_ride);
            }

            static std::string ActionText(const Guest& guest)
            {
                Formatter ft;
                formatPeepActionTo(guest, ft, false);
                return FormatStringIDLegacy(STR_STRINGID, ft.Data());
            }

            static std::vector<TileCoordsXY> BuildingTiles()
            {
                std::vector<TileCoordsXY> tiles;
                for (int32_t x = kCentre.x - 1; x <= kCentre.x + 1; x++)
                    for (int32_t y = kCentre.y - 1; y <= kCentre.y + 1; y++)
                        tiles.push_back({ x, y });
                return tiles;
            }

            // `count` guests with cash, made on the path's west end and heading for the aquarium (as the flow tests).
            void boardGuests(uint32_t count)
            {
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                const auto result = builder.currentRide(_ride).boardRiders(kPathFrom, count).finish();
                if (!result.success || result.riders.size() != count)
                {
                    violation("guests", result.success ? "made " + std::to_string(result.riders.size()) : result.error);
                    abort();
                    return;
                }
                _batchStart = _guests.size();
                for (const auto id : result.riders)
                {
                    _guests.push_back(id);
                    _guestTraces.emplace_back();
                }
                stage(std::to_string(count) + " guests with cash board at " + std::to_string(kPathFrom.x) + ","
                      + std::to_string(kPathFrom.y));
                SetPaused(true);
                settle(2);
            }

            void waitForJellyfish()
            {
                leg("jellyfish", kVisitLimit, [this] {
                    for (const auto id : _guests)
                    {
                        const auto* g = getGameState().entities.getEntity<Guest>(id);
                        if (g != nullptr && g->x == kLocationNull && ActionText(*g) == kWatchingJellyfish)
                        {
                            _watching = id;
                            _watchingText = ActionText(*g);
                            return true;
                        }
                    }
                    return false;
                });
            }

            void openWatchingGuest()
            {
                GetWindowManager()->CloseAll();
                auto* g = getGameState().entities.getEntity<Guest>(_watching);
                if (g == nullptr || GuestOpen(g) == nullptr)
                    violation("watching", "the guest window did not open");
                stage("guest " + std::to_string(_watching.ToUnderlying()) + " inside: \"" + _watchingText + "\"");
                settle(4);
            }

            void captureWindow(WindowClass cls, const std::string& name)
            {
                auto* w = GetWindowManager()->FindByClass(cls);
                if (w == nullptr)
                    violation(name, "the window closed");
                else
                    LogWindowRect(*w, name);
                still(name);
            }

            // Whether a trace went out of view, came back and has finished leaving the ride (the visit's outcome, its
            // thoughts and donation, lands as the guest leaves, after it is back in view).
            static bool InAndOut(const Zoo::PeepTrace& trace)
            {
                const auto in = std::find_if(trace.begin(), trace.end(), [](const auto& s) { return !s.visible(); });
                if (in == trace.end() || !std::any_of(in, trace.end(), [](const auto& s) { return s.visible(); }))
                    return false;
                const auto state = trace.back().state;
                return trace.back().visible() && state != PeepState::enteringRide && state != PeepState::onRide
                    && state != PeepState::leavingRide;
            }

            // Until every guest of the latest batch has been in and come out again (a guest may ride twice, so the
            // aquarium's visit count is no measure).
            void waitForVisits()
            {
                GetWindowManager()->CloseAll();
                leg("visits", kVisitLimit, [this] {
                    return std::all_of(_guestTraces.begin() + _batchStart, _guestTraces.end(), InAndOut);
                });
            }

            // Every guest of the latest batch went in, came out of the exit, and never jumped or flickered.
            void checkGuests()
            {
                const auto* found = record();
                if (found == nullptr)
                    return;
                const auto minHidden = Zoo::VisitTicks(
                    static_cast<uint32_t>(found->tanks.size()), Zoo::DistinctSpecies(*found));
                for (size_t i = _batchStart; i < _guestTraces.size(); i++)
                {
                    const auto& trace = _guestTraces[i];
                    const auto who = "guest " + std::to_string(_guests[i].ToUnderlying());
                    for (const auto& f : Zoo::TeleportsIn(trace))
                        violation(who, f);
                    for (const auto& f : Zoo::GuestHiddenSpanFaults(trace, _ride, BuildingTiles(), { kExit }, minHidden))
                        violation(who, f);
                    if (std::none_of(trace.begin(), trace.end(), [](const Zoo::PeepSample& s) { return !s.visible(); }))
                        violation(who, "never went inside");
                }
                stage(std::to_string(found->totals.visits) + " visits, donations " + std::to_string(found->totals.donations));
                if (found->totals.donations <= 0)
                    violation("guests", "nobody donated");
                view(0, 0);
            }

            // ---- neglect ---------------------------------------------------------------------------------------------

            static Zoo::SpeciesLookup Species()
            {
                return [](ObjectEntryIndex i) {
                    return GetContext()->GetObjectManager().GetLoadedObject<Zoo::AnimalObject>(i);
                };
            }

            int32_t meanWelfare() const
            {
                const auto* found = record();
                if (found == nullptr)
                    return -1;
                const auto lookup = Zoo::TankSpeciesFrom(Species());
                int32_t sum = 0, n = 0;
                for (const auto& tank : found->tanks)
                {
                    if (const auto w = Zoo::TankWelfare(tank, lookup))
                    {
                        sum += *w;
                        n++;
                    }
                }
                return n == 0 ? -1 : sum / n;
            }

            // 20 days of the aquarium's own day pass with no keeper (staged, as the M9 walk stages ages).
            void neglect()
            {
                // The guest leg ran on for days with no keeper; start from tanks as a keeper leaves them (staged), so the
                // 20 days show the whole fall.
                auto& gameState = getGameState();
                for (auto& aquarium : Zoo::GetZooState(gameState).aquariums.aquariums)
                {
                    if (aquarium.ride != _ride)
                        continue;
                    for (auto& tank : aquarium.tanks)
                        tank = Zoo::Serviced(tank);
                }
                const auto before = meanWelfare();
                for (uint32_t d = 0; d < kNeglectDays; d++)
                    Zoo::RunAquariumDay(gameState, Species());
                const auto after = meanWelfare();
                if (after >= before)
                    violation("neglect", "welfare went from " + std::to_string(before) + " to " + std::to_string(after));
                stage(std::to_string(kNeglectDays) + " days with no keeper from serviced tanks: mean welfare " + std::to_string(before) + " to "
                      + std::to_string(after));
                settle();
            }

            // A guest's new thoughts surface one at a time as it walks on (freshness 0 is not shown yet).
            static bool ShowsUnhappyThought(const Guest& g)
            {
                return std::any_of(g.thoughts.begin(), g.thoughts.end(), [](const PeepThought& t) {
                    return t.type == PeepThoughtType::animalsUnhappy && t.freshness > 0;
                });
            }

            void waitForThought()
            {
                leg("thought", kVisitLimit, [this] {
                    const auto* g = _guests.empty() ? nullptr : getGameState().entities.getEntity<Guest>(_guests.back());
                    return g == nullptr || ShowsUnhappyThought(*g);
                });
            }

            void openThoughts()
            {
                GetWindowManager()->CloseAll();
                auto* g = _guests.empty() ? nullptr : getGameState().entities.getEntity<Guest>(_guests.back());
                if (g == nullptr)
                {
                    violation("thought", "the neglect guest has gone");
                    return;
                }
                const bool unhappy = ShowsUnhappyThought(*g);
                std::string thoughts;
                for (const auto& t : g->thoughts)
                {
                    if (t.type != PeepThoughtType::none)
                        thoughts += " " + std::to_string(EnumValue(t.type)) + "/" + std::to_string(t.item) + "@" + std::to_string(t.freshness);
                }
                Log("guest " + std::to_string(g->id.ToUnderlying()) + " thoughts:" + thoughts);
                if (!unhappy)
                    violation("thought", "the guest does not show an unhappy thought about the neglected animals");
                auto* w = GuestOpen(g);
                bool pressed = false;
                for (WidgetIndex i = 0; w != nullptr && i < static_cast<WidgetIndex>(w->widgets.size()) && !pressed; i++)
                {
                    if (w->widgets[i].tooltip == STR_SHOW_GUEST_THOUGHTS_TIP)
                    {
                        w->onMouseUp(i);
                        pressed = true;
                    }
                }
                if (!pressed)
                    violation("thought", "no thoughts tab on the guest window");
                settle();
            }

            // ---- the keeper ------------------------------------------------------------------------------------------

            void hireKeeper()
            {
                GetWindowManager()->CloseAll();
                GameActions::StaffHireNewAction action(false, StaffType::zookeeper, kObjectEntryIndexNull, 0);
                // run now, as the game tick would, even though the game is paused (as the M23 tour does)
                gInUpdateCode = true;
                const auto result = GameActions::Execute(&action, getGameState());
                gInUpdateCode = false;
                if (result.error != GameActions::Status::ok)
                    Log("hire failed: " + result.getErrorMessage());
                auto* keeper = result.error != GameActions::Status::ok
                    ? nullptr
                    : getGameState().entities.tryGetEntity<Staff>(
                          result.getData<GameActions::StaffHireNewActionResult>().StaffEntityId);
                if (keeper == nullptr)
                {
                    violation("keeper", "could not hire a zookeeper");
                    abort();
                    return;
                }
                const auto at = kServiceTile.toCoordsXY();
                if (keeper->place(TileCoordsXYZ(CoordsXYZ{ at, TileElementHeight(at) }), true).error != GameActions::Status::ok)
                    violation("keeper", "could not place the zookeeper on the service tile");
                _keeper = keeper->id;
                stage("a zookeeper on " + std::to_string(kServiceTile.x) + "," + std::to_string(kServiceTile.y));
                settle(2);
            }

            void waitForService()
            {
                leg("service", kServiceLimit, [this, wentIn = false]() mutable {
                    const auto* k = getGameState().entities.getEntity<Staff>(_keeper);
                    if (k == nullptr)
                        return true;
                    wentIn = wentIn || k->x == kLocationNull;
                    return wentIn && k->x != kLocationNull;
                });
            }

            void checkKeeper()
            {
                for (const auto& f : Zoo::TeleportsIn(_keeperTrace))
                    violation("keeper", f);
                const auto faults = Zoo::HiddenSpanFaults(
                    _keeperTrace, { kServiceTile }, [](PeepState s) { return s == PeepState::servicingTanks; },
                    Zoo::kServiceTicksPerTank);
                for (const auto& f : faults)
                    violation("keeper", f);
                if (std::none_of(_keeperTrace.begin(), _keeperTrace.end(), [](const Zoo::PeepSample& s) { return !s.visible(); }))
                    violation("keeper", "never went inside");
                if (const auto* found = record(); found != nullptr && Zoo::AnyTankNeedsService(*found))
                    violation("keeper", "a tank still needs service");
                stage("the keeper serviced the tanks: mean welfare " + std::to_string(meanWelfare()));
                settle();
            }

            void openFinances()
            {
                GetWindowManager()->CloseAll();
                // this month and last, as the window shows them: the traced legs can run over a month end
                const auto& table = getGameState().park.expenditureTable;
                const auto row = EnumValue(ExpenditureType::donations);
                const auto donations = table[0][row] + table[1][row];
                if (donations <= 0)
                    violation("finances", "the Donations row is empty this month and last");
                if (FinancesOpen() == nullptr)
                    violation("finances", "the finances window did not open");
                stage("finances: Donations " + std::to_string(donations));
                settle();
            }

            void finish()
            {
                SetPaused(false);
                json_t guests = json_t::array();
                for (const auto& trace : _guestTraces)
                    guests.push_back(TraceJson(trace));
                const json_t out = { { "stills", _stills },
                                     { "staged", _staged },
                                     { "pages", _pages },
                                     { "legs", _legs },
                                     { "watching", _watchingText },
                                     { "traces", { { "guests", guests }, { "keeper", TraceJson(_keeperTrace) } } },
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
