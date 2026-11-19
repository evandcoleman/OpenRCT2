/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M20 tour (open art for guest-service stalls): start the game on a zoo park whose scenario lists the zoo stalls
 * (Duckweed Common) with ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=m20, in open mode. It saves:
 *  - m20-new-ride-shops.png: the build window on its Guest services tab, with the tab invariant checked;
 *  - gallery/m20-stalls-r<R>-z<Z>.png: the six zoo stalls in a row along a path, each facing it, at camera rotations
 *    0 to 3 and zoom 0, 1 and 2;
 *  - toilets/m20-toilets-r<R>-f<N>.png: one guest sent to the zoo toilets, frame by frame from the door tile until it
 *    is back on the path, once in each rotation that draws the door overlay (Facility.cpp, view directions 1 and 2);
 *    toilets/m20-toilets-trace.csv holds the guest's position, tile, state and screen point every tick.
 * It exits 2 on a violation: a window that does not open, a tab problem, the park not building, the guest vanishing or
 * moving more than a walking step in a tick (a teleport), standing on the toilets' tile outside a visit, crossing onto
 * or off that tile other than from the door tile, or not finishing a visit within kVisitTicks.
 */

#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <openrct2/interface/Viewport.h>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/interface/Window.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 30;
        constexpr uint32_t kViewSettleTicks = 60;
        constexpr uint8_t kRotations = 4;
        constexpr std::array<uint8_t, 3> kZooms = { 0, 1, 2 };
        // The new-ride window's Guest services tab is its sixth tab widget (NewRide.cpp: SHOP_TAB).
        constexpr int32_t kShopsTab = 6;

        constexpr uint8_t kLandHeight = 14;
        constexpr TileCoordsXY kPathFrom{ 1, 6 };
        constexpr TileCoordsXY kPathTo{ 14, 6 };
        constexpr Direction kFacingPath = 3; // -y: the path runs along y = 6
        struct GalleryStall
        {
            const char* id;
            TileCoordsXY tile;
        };
        // One tile apart, so no stall hides another; the toilets sit in the middle of the row.
        constexpr std::array<GalleryStall, 6> kGallery = { {
            { "zoo.ride.food_stall", { 2, 7 } },
            { "zoo.ride.drink_stall", { 4, 7 } },
            { "zoo.ride.toilets", { 6, 7 } },
            { "zoo.ride.info_kiosk", { 8, 7 } },
            { "zoo.ride.first_aid", { 10, 7 } },
            { "zoo.ride.gift_shop", { 12, 7 } },
        } };
        constexpr size_t kToiletsIndex = 2;
        constexpr TileCoordsXY kToiletsDoorTile{ 6, 6 };
        constexpr TileCoordsXY kGalleryCentre{ 7, 7 };

        // The toilets' door faces -y; with that element direction these camera rotations paint view directions 1 and 2,
        // the two with a door overlay (checked against the log: Facility.cpp draws base + ((d + 2) & 3)).
        constexpr std::array<uint8_t, 2> kGuestRotations = { 2, 3 };
        constexpr uint8_t kToiletNeed = 200;
        constexpr money64 kGuestCash = 100.00_GBP;
        constexpr uint8_t kGuestLostCountdown = 200;
        constexpr uint8_t kSated = 255;
        constexpr int32_t kMaxStepPerTick = 4;
        constexpr uint32_t kVisitTicks = 6000;
        // Frames: every kWalkEvery ticks while the guest crosses the door, every kInsideEvery while it is inside.
        constexpr uint32_t kWalkEvery = 4;
        constexpr uint32_t kInsideEvery = 150;
        constexpr uint32_t kAfterFrames = 8;

        [[noreturn]] void Violation(const std::string& message)
        {
            Log("VIOLATION " + message);
            std::fflush(nullptr);
            std::_Exit(2);
        }

        class M20Tour final : public ITour
        {
        public:
            explicit M20Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                _steps.push_back([this] { openShops(); });
                _steps.push_back([this] { captureShops(); });
                _steps.push_back([this] { buildGallery(); });
                for (uint8_t rotation = 0; rotation < kRotations; rotation++)
                {
                    for (const auto zoom : kZooms)
                    {
                        _steps.push_back([this, rotation, zoom] { view(kGalleryCentre, rotation, zoom); });
                        _steps.push_back([this, rotation, zoom] {
                            SaveScreenshot(
                                _outDir / "gallery",
                                "m20-stalls-r" + std::to_string(rotation) + "-z" + std::to_string(zoom) + ".png");
                            settle(2);
                        });
                    }
                }
                for (size_t pass = 0; pass < kGuestRotations.size(); pass++)
                    _steps.push_back([this, pass] { startVisit(pass); });
                _steps.push_back([this] { finish(); });
            }

            void tick() override
            {
                if (_tracing)
                    traceTick();
                if (_wait > 0)
                {
                    _wait--;
                    return;
                }
                if (_next < _steps.size())
                {
                    auto step = std::move(_steps[_next++]);
                    step();
                }
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            size_t _next{};
            uint32_t _wait{ 120 };
            RideId _toilets{ RideId::GetNull() };
            EntityId _guest{ EntityId::GetNull() };
            std::ofstream _trace;
            bool _tracing{};
            size_t _pass{};
            uint32_t _visitTicks{};
            uint32_t _frame{};
            uint32_t _sinceFrame{};
            uint32_t _afterFrames{};
            bool _wentInside{};
            uint32_t _customersBefore{};
            std::optional<uint32_t> _lastTick;
            CoordsXYZ _lastPos{};
            TileCoordsXY _lastTile{};

            void settle(uint32_t ticks = kSettleTicks)
            {
                Drawing::GfxInvalidateScreen();
                _wait = ticks;
            }

            // ---- the build window ----

            void openShops()
            {
                GetWindowManager()->CloseAll();
                auto* w = NewRideOpen();
                if (w == nullptr)
                    Violation("the build window did not open");
                int32_t tabs = 0;
                for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w->widgets.size()); i++)
                {
                    if (w->widgets[i].type == WidgetType::tab && ++tabs == kShopsTab)
                    {
                        w->onMouseDown(i);
                        settle();
                        return;
                    }
                }
                Violation("the build window has no Guest services tab");
            }

            void captureShops()
            {
                auto* w = GetWindowManager()->FindByClass(WindowClass::constructRide);
                if (w == nullptr)
                    Violation("the build window closed");
                if (const auto problem = TabsProblem(*w))
                    Violation("m20-new-ride-shops.png: " + *problem);
                LogWindowRect(*w, "m20-new-ride-shops.png");
                SaveScreenshot(_outDir, "m20-new-ride-shops.png");
                GetWindowManager()->CloseAll();
                settle();
            }

            // ---- the gallery ----

            void buildGallery()
            {
                GetWindowManager()->CloseAll();
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext());
                builder.map(18, 14)
                    .flatLand(kLandHeight)
                    .ownAll()
                    .loadObject(Zoo::ScriptedParkBuilder::kDefaultSpecies)
                    .ridesEnabled(false)
                    .pathLine(kPathFrom, kPathTo);
                for (const auto& stall : kGallery)
                    builder.shop(stall.id, stall.tile, kFacingPath);
                const auto result = builder.finish();
                if (!result.success)
                    Violation("the gallery: " + result.error);
                if (result.rides.size() != kGallery.size())
                    Violation("the gallery built " + std::to_string(result.rides.size()) + " stalls");
                _toilets = result.rides[kToiletsIndex];
                // Building resets the game state, which closes every window; reopen them as a park load does.
                GameCreateWindows();
                ZooUiShowcaseMaybeStart();
                std::filesystem::create_directories(_outDir / "gallery");
                std::filesystem::create_directories(_outDir / "toilets");
                settle(kViewSettleTicks);
            }

            void view(const TileCoordsXY& tile, uint8_t rotation, uint8_t zoom)
            {
                auto* main = WindowGetMain();
                if (main == nullptr || main->viewport == nullptr)
                    Violation("no main view");
                WindowZoomSet(*main, ZoomLevel{ static_cast<int8_t>(zoom) }, false);
                for (uint8_t turns = 0; turns < kRotations && main->viewport->rotation != rotation; turns++)
                    ViewportRotateSingle(main, 1);
                if (main->viewport->rotation != rotation)
                    Violation("could not turn the camera to rotation " + std::to_string(rotation));
                const auto centre = tile.toCoordsXY().toTileCentre();
                WindowScrollToLocation(*main, { centre, kLandHeight * kCoordsZStep });
                Log("view r" + std::to_string(rotation) + " z" + std::to_string(zoom));
                settle(kViewSettleTicks);
            }

            // ---- a guest visits the toilets ----

            Guest* guest()
            {
                return getGameState().entities.getEntity<Guest>(_guest);
            }

            void startVisit(size_t pass)
            {
                _pass = pass;
                const auto rotation = kGuestRotations[pass];
                if (_guest.IsNull())
                {
                    // One guest on the path, fed and watered, so the toilets are all it wants. A low hunger or thirst
                    // is a hungry or thirsty guest: its thought re-heads it to a food stall, and a guest holding food is
                    // never sent to the toilets (Guest.cpp GuestHeadForNearestRideWithSpecialType).
                    const auto from = kPathFrom.toCoordsXY().toTileCentre();
                    auto* spawned = Guest::generate({ from, TileElementHeight(from) });
                    if (spawned == nullptr)
                        Violation("no room for the guest");
                    spawned->outsideOfPark = false;
                    spawned->cashInPocket = kGuestCash;
                    spawned->hunger = kSated;
                    spawned->thirst = kSated;
                    spawned->guestIsLostCountdown = kGuestLostCountdown;
                    _guest = spawned->id;
                    _trace.open(_outDir / "toilets" / "m20-toilets-trace.csv");
                    _trace << "pass,rotation,tick,x,y,z,tileX,tileY,state,subState,toilet,screenX,screenY,frame\n";
                }
                auto* g = guest();
                if (g == nullptr)
                    Violation("the guest is gone before visit " + std::to_string(pass));
                auto* toilets = GetRide(_toilets);
                _customersBefore = toilets->totalCustomers;
                g->toilet = kToiletNeed;
                // A guest never uses the same shop twice in a row (GuestShouldGoToShop); the second visit is staged.
                g->previousRide = RideId::GetNull();
                g->guestHeadingToRideId = _toilets;
                g->resetPathfindGoal();
                Log("visit " + std::to_string(pass) + ": the guest heads for the toilets, rotation " + std::to_string(rotation));
                _visitTicks = 0;
                _frame = 0;
                _sinceFrame = 0;
                _afterFrames = 0;
                _wentInside = false;
                _lastTick.reset();
                _tracing = true;
                // The view goes over the toilets, then the steps below wait while traceTick() records the visit.
                _steps.insert(_steps.begin() + static_cast<std::ptrdiff_t>(_next), [this] { awaitVisitEnd(); });
                view(kGallery[kToiletsIndex].tile, rotation, 0);
            }

            // Re-queued every tick until traceTick() ends the visit.
            void awaitVisitEnd()
            {
                if (_tracing)
                    _steps.insert(_steps.begin() + static_cast<std::ptrdiff_t>(_next), [this] { awaitVisitEnd(); });
            }

            void traceTick()
            {
                const auto now = getGameState().currentTicks;
                if (_lastTick == now)
                    return;
                auto* g = guest();
                if (g == nullptr)
                    Violation("the guest vanished at tick " + std::to_string(now));
                const auto pos = g->getLocation();
                const TileCoordsXY tile{ pos };
                const auto& toiletsTile = kGallery[kToiletsIndex].tile;
                const bool onToilets = tile == toiletsTile;
                if (onToilets && g->state != PeepState::enteringRide && g->state != PeepState::falling)
                    Violation("on the toilets' tile in state " + std::to_string(static_cast<int>(g->state)));
                if (_lastTick.has_value())
                {
                    const auto dt = static_cast<int32_t>(now - *_lastTick);
                    const auto step = std::max(std::abs(pos.x - _lastPos.x), std::abs(pos.y - _lastPos.y));
                    if (step > kMaxStepPerTick * dt)
                        Violation("teleport of " + std::to_string(step) + " in " + std::to_string(dt) + " ticks at tick "
                                  + std::to_string(now));
                    if ((_lastTile == toiletsTile) != onToilets)
                    {
                        const auto other = onToilets ? _lastTile : tile;
                        if (other != kToiletsDoorTile)
                            Violation("crossed the toilets' edge from " + std::to_string(other.x) + "," + std::to_string(other.y));
                    }
                }
                if (tile == kToiletsDoorTile && _lastTile != kToiletsDoorTile)
                {
                    // Why a guest at the door goes in or not (Peep.cpp PeepInteractWithShop, GuestShouldGoToShop).
                    const auto* ride = GetRide(_toilets);
                    Log("at the door: tick " + std::to_string(now) + ", ride status " + std::to_string(static_cast<int>(ride->status))
                        + ", price " + std::to_string(RideGetPrice(*ride)) + ", toilet " + std::to_string(g->toilet)
                        + ", previous ride " + std::to_string(g->previousRide.ToUnderlying()) + ", leaving park "
                        + std::to_string(g->peepFlags.has(PeepFlag::leavingPark)) + ", thought "
                        + std::to_string(static_cast<int>(g->thoughts[0].type)));
                }
                _wentInside |= onToilets;

                // A frame while the guest is at the door or inside (sparser while it sits inside), and a few after.
                const bool atDoor = onToilets || tile == kToiletsDoorTile;
                const bool inside = onToilets && g->rideSubState == PeepRideSubState::interactShop;
                const bool visitDone = _wentInside && !onToilets && GetRide(_toilets)->totalCustomers > _customersBefore;
                _sinceFrame++;
                std::string frameName;
                const bool viewReady = _wait == 0;
                if (viewReady && (atDoor || (visitDone && _afterFrames < kAfterFrames))
                    && _sinceFrame >= (inside ? kInsideEvery : kWalkEvery))
                {
                    frameName = "m20-toilets-r" + std::to_string(kGuestRotations[_pass]) + "-f" + std::to_string(_frame++) + ".png";
                    SaveScreenshot(_outDir / "toilets", frameName);
                    Drawing::GfxInvalidateScreen();
                    _sinceFrame = 0;
                    if (visitDone)
                        _afterFrames++;
                }
                const auto screen = WorldToScreen(pos);
                _trace << _pass << ',' << static_cast<int>(kGuestRotations[_pass]) << ',' << now << ',' << pos.x << ',' << pos.y
                       << ',' << pos.z << ',' << tile.x << ',' << tile.y << ',' << static_cast<int>(g->state) << ','
                       << static_cast<int>(g->rideSubState) << ',' << static_cast<int>(g->toilet) << ','
                       << (screen ? std::to_string(screen->x) : "") << ',' << (screen ? std::to_string(screen->y) : "") << ','
                       << frameName << '\n';
                _lastTick = now;
                _lastPos = pos;
                _lastTile = tile;

                if (visitDone && _afterFrames >= kAfterFrames)
                {
                    Log("visit " + std::to_string(_pass) + " done: " + std::to_string(_frame) + " frames, "
                        + std::to_string(_visitTicks) + " ticks");
                    _tracing = false;
                    return;
                }
                if (++_visitTicks > kVisitTicks)
                    Violation("visit " + std::to_string(_pass) + " did not finish within " + std::to_string(kVisitTicks) + " ticks");
            }

            void finish()
            {
                _trace.close();
                Log("m20 tour done");
                QuitShowcase();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM20Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M20Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
