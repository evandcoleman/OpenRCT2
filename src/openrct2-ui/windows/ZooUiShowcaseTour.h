/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/interface/ScreenCoords.hpp>
#include <openrct2/world/Location.hpp>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace OpenRCT2
{
    struct WindowBase;
}

namespace OpenRCT2::Ui::Windows::Showcase
{
    // How long a tour waits for the game to quit before it leaves the process itself (M19 review, D-2912).
    constexpr std::chrono::seconds kQuitWatchdog{ 30 };

    // Ends a tour. ContextQuit() opens the save prompt once the scene is older than 3840 frames, and nothing answers it
    // in a scripted run: a long tour logged "done" and sat there holding a `heavy` slot. This finishes the game loop
    // without the prompt, and a watchdog leaves the process if shutdown still stalls, so no tour can hold the queue.
    inline void QuitShowcase()
    {
        std::thread([] {
            std::this_thread::sleep_for(kQuitWatchdog);
            std::fflush(nullptr);
            std::_Exit(0);
        }).detach();
        GetContext()->Finish();
    }

    // One scripted UI tour (ZooUiShowcase.cpp). The driver window calls tick() from its update; a tour lives for the
    // whole process, so it carries on across park loads and the title scene, which close every window.
    class ITour
    {
    public:
        virtual ~ITour() = default;
        virtual void tick() = 0;
    };

    // A tile for an escaped animal east of `pen`: the nearest one at least kLooseClearance tiles from every enclosure
    // in `enclosures` (the pen's own included), so the sim does not take it for a resident of a neighbouring pen.
    // Searches east of the pen's last column, row by row around its second-to-last row; nullopt if none is free.
    inline std::optional<TileCoordsXY> FindLooseTileEast(
        const std::vector<TileCoordsXY>& pen, const std::vector<std::vector<TileCoordsXY>>& enclosures,
        const std::function<bool(const TileCoordsXY&)>& isUsable)
    {
        constexpr int32_t kLooseClearance = 2;
        constexpr int32_t kSearchColumns = 24;
        constexpr int32_t kSearchRowSpread = 3;
        if (pen.empty())
            return std::nullopt;
        const auto maxX = std::max_element(pen.begin(), pen.end(), [](const auto& a, const auto& b) { return a.x < b.x; })->x;
        const auto maxY = std::max_element(pen.begin(), pen.end(), [](const auto& a, const auto& b) { return a.y < b.y; })->y;
        const auto isClear = [&](const TileCoordsXY& tile) {
            for (const auto& tiles : enclosures)
            {
                for (const auto& other : tiles)
                {
                    if (std::abs(other.x - tile.x) < kLooseClearance && std::abs(other.y - tile.y) < kLooseClearance)
                        return false;
                }
            }
            return isUsable(tile);
        };
        for (int32_t dx = 1; dx <= kSearchColumns; dx++)
        {
            for (int32_t dy = 0; dy <= 2 * kSearchRowSpread; dy++)
            {
                // Rows in the order 0, +1, -1, +2, -2 ... around maxY - 1.
                const auto offset = (dy % 2 == 1) ? (dy + 1) / 2 : -(dy / 2);
                const TileCoordsXY tile{ maxX + dx, maxY - 1 + offset };
                if (isClear(tile))
                    return tile;
            }
        }
        return std::nullopt;
    }

    void Log(const std::string& message);
    // Where the main view is scrolled to (its viewPos); nullopt without one.
    std::optional<ScreenCoordsXY> MainViewPosition();

    // Scrolling and zooming ease in over several frames: call tick() once per game tick after moving the view, and
    // capture only once it returns true, when the view has stood still for kTicks (or has no main view). A view that
    // never settles (one following an entity) is let through after kMaxTicks.
    class StillView
    {
    public:
        static constexpr uint32_t kTicks = 10;
        static constexpr uint32_t kMaxTicks = 400;

        void reset()
        {
            _ticks = 0;
            _waited = 0;
            _last.reset();
        }

        bool tick()
        {
            const auto now = MainViewPosition();
            _ticks = _waited > 0 && now == _last ? _ticks + 1 : 0;
            _last = now;
            return _ticks >= kTicks || ++_waited > kMaxTicks;
        }

    private:
        uint32_t _ticks{};
        uint32_t _waited{};
        std::optional<ScreenCoordsXY> _last;
    };

    // Where a world position appears on the screen through the main view; nullopt without one.
    std::optional<ScreenCoordsXY> WorldToScreen(const CoordsXYZ& world);
    // Saves the current frame as `outDir/name`; logs the result.
    void SaveScreenshot(const std::filesystem::path& outDir, const std::string& name);
    // Invariant (M17, D-2714): every visible, enabled tab of `w` is a full tab and no two overlap. The first problem,
    // or nullopt.
    std::optional<std::string> TabsProblem(const WindowBase& w);
    // Logs `w`'s rectangle (WxH+X+Y) for cropping, with what it shows.
    void LogWindowRect(const WindowBase& w, const std::string& what);

    // ZOO_UI_SHOWCASE_TOUR=m8 (PLAN M8 step 10): the rides-off and legacy-off walk.
    std::unique_ptr<ITour> CreateM8Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m9 (M9 step 10): the lifecycle windows, a sale and a birth.
    std::unique_ptr<ITour> CreateM9Tour(std::filesystem::path outDir);

    // ZOO_UI_SHOWCASE_TOUR=m10 (M10 step 9): every species, juvenile, fence and the keeper at zoom 0, 1 and 2.
    std::unique_ptr<ITour> CreateM10Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m11 (M11 step 12): the care windows, the vet, a treatment and a recapture.
    std::unique_ptr<ITour> CreateM11Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m12 (M12 step 11): the scenario list, pointing at each zoo scenario in turn.
    std::unique_ptr<ITour> CreateM12Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m13 (M13 step 8): staff task names, the escapee's window, the gate's swing, every zoo window.
    std::unique_ptr<ITour> CreateM13Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m14 (M14 step 9): the pen gate staged shut, half open and open, and a keeper crossing.
    std::unique_ptr<ITour> CreateM14Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m15 (M15 step 14): a gallery of stalls on every slope and on raised ground, then consecutive
    // frames of a pond and its paths, to watch them move.
    std::unique_ptr<ITour> CreateM15Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m17 (M17 playtest fixes): the build, staff and scenery windows' tabs and a guest watching a pen.
    std::unique_ptr<ITour> CreateM17Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m18 (M18 step 11): the zoo's new-ride tabs, the research windows, then a monorail crossing a
    // zebra pen, frame by frame.
    std::unique_ptr<ITour> CreateM18Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m19 (M19 step 11): the refusal error windows, then the suspended monorail and the chairlift
    // crossing a pen, frame by frame (RCT2 mode only).
    std::unique_ptr<ITour> CreateM19Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m20 (M20 step 9): the build window's Guest services tab, the six zoo stalls in every rotation
    // at zoom 0 to 2, then a guest entering and leaving the zoo toilets, frame by frame with a per-tick trace.
    std::unique_ptr<ITour> CreateM20Tour(std::filesystem::path outDir);
    std::unique_ptr<ITour> CreateM21bTour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m21c (M21c): the walk-through aviary: a macaw flying perch to perch, a guest walking the path
    // through both doors, a bird escaping through a missing net panel, frame by frame with a per-tick trace.
    std::unique_ptr<ITour> CreateM21cTour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m22a (M22a step 10): the Family rides tab in open mode, then the zoo carousel turning with
    // riders at every rotation and zoom 0 to 2, and consecutive frames, with a per-tick trace.
    std::unique_ptr<ITour> CreateM22aTour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m22b (M22b step 17): the m18 ride-through exhibit in open mode: the zoo monorail over the
    // zebras at every rotation and zoom 0 to 2, and standing at the station, with a per-tick train trace.
    std::unique_ptr<ITour> CreateM22bTour(std::filesystem::path outDir);
    std::unique_ptr<ITour> CreateM23Tour(std::filesystem::path outDir);
    // The M24 aquarium tour (ZooUiShowcaseM24.cpp).
    std::unique_ptr<ITour> CreateM24Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=queue (D-3831): the Footpath window's queue dropdown, then a queue line placed through it.
    std::unique_ptr<ITour> CreateQueueTour(std::filesystem::path outDir);
    // Habitat info (D-3490): the pen window's Habitat tab and the species card. ZOO_UI_SHOWCASE_TOUR=habitat.
    std::unique_ptr<ITour> CreateHabitatTour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=newride (D-3573): the build window's shown tabs, one capture each, on any loaded park.
    std::unique_ptr<ITour> CreateNewRideTabsTour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=alist (D-3500): the Animals tab of the rides and stalls list, sorted by several stats.
    std::unique_ptr<ITour> CreateAnimalListTour(std::filesystem::path outDir);
    std::unique_ptr<ITour> CreateAwardsTour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=animalmove (D-3480): the animal window's pick-up button, a refused and a valid drop, a cancel,
    // the button disabled by an encounter, and a per-tick trace of the animal through both runs.
    std::unique_ptr<ITour> CreateMoveTour(std::filesystem::path outDir);
} // namespace OpenRCT2::Ui::Windows::Showcase
