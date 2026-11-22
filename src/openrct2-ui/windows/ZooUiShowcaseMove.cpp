/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The animal-move tour (D-3480): start the game on any zoo park with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=animalmove, in RCT2 mode. It replaces the park with two steel pens side by side and then drives
 * the animal window's pick-up button and tool:
 *  - animalmove-window.png: the animal window with the pick-up button, its rectangle logged for cropping;
 *  - animalmove-carrying.png: the animal picked up, hidden in its pen, and the sprite at the cursor over the other pen;
 *  - animalmove-refused.png: a drop on open land, which shows the usual refusal and leaves the animal in hand;
 *  - animalmove-dropped.png: the same animal dropped in the other pen;
 *  - animalmove-cancelled.png: picked up again and cancelled, back where it stood;
 *  - animalmove-blocked.png: the window of an animal in an encounter, with the button disabled;
 *  - move-trace.csv / move-trace.json: the animal's position and whether it is drawn, every tick of both runs.
 * It exits 2 on a violation: a missing button, a pickup or drop that does not do what it should, the trace showing the
 * animal flicker or jump anywhere but the pickup and the drop, or a disabled button without its reason.
 */

#include "../zoo/ZooUiStringIds.h"
#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/interface/Window.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalMoveAction.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        using Zoo::Animal;

        constexpr uint32_t kStartWait = 120;
        constexpr uint32_t kSettleTicks = 30;
        constexpr uint32_t kHeldTicks = 60;
        constexpr uint32_t kAfterTicks = 60;
        constexpr uint32_t kBurstFrames = 40;
        constexpr uint32_t kBurstGapTicks = 25;
        constexpr uint32_t kBeforeTicks = 40;
        // A capybara walks 0.23 tiles a game-second: well under 2 units a tick (kCapybaraTicksPerTile in the tests).
        constexpr int32_t kMaxStepPerTick = 2;
        constexpr TileCoordsXY kPenAMin{ 4, 4 };
        constexpr TileCoordsXY kPenAMax{ 7, 7 };
        constexpr TileCoordsXY kPenBMin{ 12, 4 };
        constexpr TileCoordsXY kPenBMax{ 15, 7 };
        constexpr TileCoordsXY kOpenLand{ 20, 16 };
        constexpr TileCoordsXY kDropTile{ 14, 6 };
        constexpr TileCoordsXY kViewTile{ 10, 6 };
        constexpr std::string_view kSteelFence = "zoo.wall.fence_steel";

        struct Sample
        {
            uint32_t tick{};
            CoordsXYZ position;
            bool shown{};
            bool held{};
        };

        class MoveTour final : public ITour
        {
        public:
            explicit MoveTour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                _steps = {
                    [this] { buildPark(); },
                    [this] { openWindow(); },
                    [this] { captureWindow(); },
                    [this] { pickUpAndHover(); },
                    [this] { hoverHeld(); },
                    [this] { captureCarrying(); },
                    [this] { captureRefused(); },
                    [this] { drop(); },
                    [this] { checkDrop(); },
                    [this] { captureDropped(); },
                    [this] { cancelRun(); },
                    [this] { hoverSecond(); },
                    [this] { cancelTool(); },
                    [this] { checkCancelled(); },
                    [this] { captureCancelled(); },
                    [this] { closeWhilePickingUp(); },
                    [this] { checkClosedWhilePickingUp(); },
                    [this] { closeupPen(); },
                    [this] { captureCloseup(); },
                    [this] { captureWaterBurst(); },
                    [this] { blockedAnimal(); },
                    [this] { captureBlocked(); },
                    [this] { finish(); },
                };
            }

            void tick() override
            {
                sampleNow();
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
            uint32_t _wait{ kStartWait };
            uint32_t _tick{};
            uint32_t _tickBefore{};
            EntityId _animal{ EntityId::GetNull() };
            EntityId _other{ EntityId::GetNull() };
            std::vector<Sample> _trace;
            size_t _dropRunStart{};
            size_t _cancelRunStart{};
            CoordsXYZ _positionBefore;
            uint8_t _stressBefore{};
            std::vector<std::string> _violations;
            json_t _facts = json_t::object();
            bool _waterBurst{};
            uint32_t _burstFrames{};

            void settle(uint32_t ticks = kSettleTicks)
            {
                Drawing::GfxInvalidateScreen();
                _wait = ticks;
            }

            void violation(const std::string& what)
            {
                _violations.push_back(what);
                Log("VIOLATION " + what);
            }

            Animal* animal(EntityId id) const
            {
                return getGameState().entities.getEntity<Animal>(id);
            }

            void sampleNow()
            {
                const auto* a = animal(_animal);
                if (a == nullptr || _next < 3)
                    return;
                _trace.push_back({ _tick++, a->getLocation(), !a->isHeld() && a->x != kLocationNull, a->isHeld() });
            }

            void buildPark()
            {
                GetWindowManager()->CloseAll();
                // ZOO_UI_SHOWCASE_SPECIES names the species object to move (the capybara by default), so each new
                // species gets its own capture through this tour.
                const char* chosen = std::getenv("ZOO_UI_SHOWCASE_SPECIES");
                const std::string_view species = chosen != nullptr && *chosen != '\0'
                    ? std::string_view{ chosen }
                    : Zoo::ScriptedParkBuilder::kDefaultSpecies;
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext());
                builder.map(24, 20).flatLand(14).ownAll().pathLine({ 3, 3 }, { 16, 3 });
                // ZOO_UI_SHOWCASE_POND=<land steps> digs a 2x2 pool inside pen A (before its fence: digging clears walls),
                // so a swimmer or wader can be captured in the water (the swim audit, D-3653). Capture only: the tour's
                // move checks assume dry pens.
                if (const char* pond = std::getenv("ZOO_UI_SHOWCASE_POND"); pond != nullptr && *pond != '\0')
                {
                    const auto steps = static_cast<uint8_t>(std::max(1, std::atoi(pond)));
                    for (int32_t y = kPenAMin.y + 1; y <= kPenAMin.y + 2; y++)
                        for (int32_t x = kPenAMin.x + 1; x <= kPenAMin.x + 2; x++)
                            builder.pool({ x, y }, steps);
                    _waterBurst = true;
                }
                const auto result = builder.fenceRect(kPenAMin, kPenAMax, kSteelFence)
                                        .fenceRect(kPenBMin, kPenBMax, kSteelFence)
                                        .animal({ 5, 5 }, species)
                                        .animal({ 6, 6 }, species)
                                        .animal({ 13, 5 }, species)
                                        .finish();
                if (!result.success)
                {
                    violation("the park: " + result.error);
                    finish();
                    return;
                }
                // Building resets the game state, which closes every window, this tour's driver among them.
                GameCreateWindows();
                ZooUiShowcaseMaybeStart();
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    const auto centre = kViewTile.toCoordsXY().toTileCentre();
                    WindowScrollToLocation(*main, { centre, TileElementHeight(centre) });
                }
                std::vector<Animal*> animals;
                for (auto* a : EntityList<Animal>())
                    animals.push_back(a);
                if (animals.size() < 3)
                {
                    violation("the park has " + std::to_string(animals.size()) + " animals, expected 3");
                    finish();
                    return;
                }
                _animal = animals[0]->id;
                _other = animals[1]->id;
                settle();
            }

            WindowBase* animalWindow(EntityId id) const
            {
                return GetWindowManager()->FindByNumber(WindowClass::zooAnimal, id.ToUnderlying());
            }

            // The pick-up button, by its icon: the one visible flat button with a pick-up tooltip.
            const Widget* pickupButton(const WindowBase& w) const
            {
                for (const auto& widget : w.widgets)
                {
                    if (widget.tooltip == STR_ZOO_MOVE_ANIMAL_TIP || widget.tooltip == STR_ZOO_MOVE_BLOCKED_ENCOUNTER_TIP
                        || widget.tooltip == STR_ZOO_MOVE_BLOCKED_CARE_TIP)
                        return &widget;
                }
                return nullptr;
            }

            void openWindow()
            {
                ZooAnimalOpen(_animal);
                settle();
            }

            void captureWindow()
            {
                auto* w = animalWindow(_animal);
                if (w == nullptr)
                {
                    violation("the animal window did not open");
                    return;
                }
                const auto* button = pickupButton(*w);
                if (button == nullptr || !button->isVisible())
                    violation("the animal window has no pick-up button");
                else if (button->flags.has(WidgetFlag::isDisabled))
                    violation("the pick-up button is disabled for a free animal");
                else
                    _facts["button"] = { { "tooltip", button->tooltip }, { "left", button->left }, { "top", button->top } };
                LogWindowRect(*w, "animal window with the pick-up button");
                SaveScreenshot(_outDir, "animalmove-window.png");
                settle(kBeforeTicks);
            }

            std::optional<ScreenCoordsXY> screenOf(const TileCoordsXY& tile) const
            {
                const auto centre = tile.toCoordsXY().toTileCentre();
                return WorldToScreen({ centre, TileElementHeight(centre) });
            }

            void hoverOver(const TileCoordsXY& tile)
            {
                const auto at = screenOf(tile);
                if (!at.has_value())
                {
                    violation("no main view to hover in");
                    return;
                }
                const auto seen = ScreenGetMapXY(*at, nullptr);
                const auto vpos = MainViewPosition();
                Log("view at " + (vpos.has_value() ? std::to_string(vpos->x) + "," + std::to_string(vpos->y) : std::string("none")));
                Log("hover at (" + std::to_string(at->x) + "," + std::to_string(at->y) + ") -> tile "
                    + (seen.has_value() ? std::to_string(seen->x / 32) + "," + std::to_string(seen->y / 32) : std::string("none")));
                ZooAnimalMoveHover(_animal, *at);
            }

            // Game actions run on the next tick, so every step that issues one waits a few ticks before it checks.
            static constexpr uint32_t kActionTicks = 3;

            void pickUpAndHover()
            {
                _dropRunStart = 0;
                _positionBefore = animal(_animal)->getLocation();
                ZooAnimalMovePickUp(_animal);
                settle(kActionTicks);
            }

            void hoverHeld()
            {
                if (!animal(_animal)->isHeld())
                    violation("the pick-up button did not pick the animal up");
                hoverOver(kDropTile);
                settle(kHeldTicks);
            }

            void captureCarrying()
            {
                Drawing::GfxInvalidateScreen();
                const auto vpos = MainViewPosition();
                Log("view at capture " + (vpos.has_value() ? std::to_string(vpos->x) + "," + std::to_string(vpos->y) : std::string("none")));
                SaveScreenshot(_outDir, "animalmove-carrying.png");
                _positionBefore = animal(_animal)->getLocation();
                ZooAnimalMoveDrop(_animal, kOpenLand);
                settle(10);
            }

            void captureRefused()
            {
                const auto* a = animal(_animal);
                if (a == nullptr || !a->isHeld())
                    violation("a drop on open land did not leave the animal in hand");
                else if (a->getLocation() != _positionBefore)
                    violation("a refused drop moved the animal");
                SaveScreenshot(_outDir, "animalmove-refused.png");
                settle(2);
            }

            void drop()
            {
                _stressBefore = animal(_animal)->stress;
                ZooAnimalMoveDrop(_animal, kDropTile);
                settle(kActionTicks);
            }

            void checkDrop()
            {
                const auto* a = animal(_animal);
                if (a == nullptr || a->isHeld())
                    violation("the drop in the other pen left the animal in hand");
                else
                {
                    if (TileCoordsXY(CoordsXY{ a->x, a->y }) != kDropTile)
                        violation("the animal is not on the drop tile");
                    if (a->stress != _stressBefore + Zoo::kAnimalMoveStress)
                        violation("the move did not add its stress");
                    _facts["drop"] = { { "stress", a->stress }, { "enclosure", a->enclosure.ToUnderlying() } };
                }
                settle(kAfterTicks);
            }

            void captureDropped()
            {
                SaveScreenshot(_outDir, "animalmove-dropped.png");
                check("drop", _dropRunStart, _trace.size(), 1);
                settle(2);
            }

            void cancelRun()
            {
                _cancelRunStart = _trace.empty() ? 0 : _trace.size() - 1;
                _positionBefore = animal(_animal)->getLocation();
                ZooAnimalMovePickUp(_animal);
                settle(kActionTicks);
            }

            void hoverSecond()
            {
                if (!animal(_animal)->isHeld())
                    violation("the second pick-up failed");
                hoverOver(kViewTile);
                settle(kHeldTicks);
            }

            // Esc or a right-click: the tool is cancelled and the window puts the animal back.
            void cancelTool()
            {
                ToolCancel();
                settle(kActionTicks);
            }

            void checkCancelled()
            {
                const auto* a = animal(_animal);
                if (a == nullptr || a->isHeld())
                    violation("cancelling left the animal in hand");
                else if (a->getLocation() != _positionBefore)
                    violation("cancelling did not put the animal back exactly where it stood");
                settle(kAfterTicks);
            }

            void captureCancelled()
            {
                SaveScreenshot(_outDir, "animalmove-cancelled.png");
                check("cancel", _cancelRunStart, _trace.size(), 0);
                settle(2);
            }

            // The window closes before the pick-up lands (a multiplayer round trip): the callback finds no window and
            // puts the animal back, so it is never stranded in hand (D-3486).
            void closeWhilePickingUp()
            {
                _positionBefore = animal(_animal)->getLocation();
                _tickBefore = _tick;
                ZooAnimalMovePickUp(_animal);
                if (auto* w = animalWindow(_animal))
                    GetWindowManager()->Close(*w);
                settle(kActionTicks * 2);
            }

            void checkClosedWhilePickingUp()
            {
                const auto* a = animal(_animal);
                if (a == nullptr || a->isHeld())
                    violation("closing the window during a pick-up stranded the animal in hand");
                else if (const auto here = a->getLocation();
                         std::abs(here.x - _positionBefore.x) + std::abs(here.y - _positionBefore.y)
                         > kMaxStepPerTick * static_cast<int32_t>(_tick - _tickBefore + 1))
                {
                    // The animal keeps roaming until the pick-up lands, so it may walk, never jump (D-3486).
                    violation("closing the window during a pick-up jumped the animal");
                }
                settle(2);
            }

            // A close-up of the first pen at zoom 0 with every window closed, for reviewing a species' sprites in its pen.
            void closeupPen()
            {
                for (const auto id : { _animal, _other })
                    if (auto* w = animalWindow(id))
                        GetWindowManager()->Close(*w);
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    const auto centre = TileCoordsXY{ (kPenAMin.x + kPenAMax.x + 1) / 2, (kPenAMin.y + kPenAMax.y + 1) / 2 }
                                            .toCoordsXY()
                                            .toTileCentre();
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    WindowScrollToLocation(*main, { centre, TileElementHeight(centre) });
                }
                settle(kHeldTicks);
            }

            void captureCloseup()
            {
                SaveScreenshot(_outDir, "animalmove-closeup.png");
                settle(2);
            }

            // Sends every animal in pen A to the tile `targetOf(index)` gives it, by its own walking (a roam target, as the
            // sim sets one).
            template<typename TargetOf>
            static void sendPenAAnimals(TargetOf targetOf)
            {
                int32_t index = 0;
                for (auto* a : EntityList<Animal>())
                {
                    const TileCoordsXY tile{ CoordsXY{ a->x, a->y } };
                    if (tile.x < kPenAMin.x || tile.x > kPenAMax.x || tile.y < kPenAMin.y || tile.y > kPenAMax.y)
                        continue;
                    a->state = Zoo::AnimalState::roaming;
                    a->subState = 0;
                    a->stateTimer = 0;
                    a->destination = targetOf(index).toCoordsXY().toTileCentre();
                    index++;
                }
            }

            // With the pool option, a frame every kBurstGapTicks while the animals roam in and out of the water.
            void captureWaterBurst()
            {
                if (!_waterBurst || _burstFrames >= kBurstFrames)
                    return;
                // The first frame sends each animal in pen A to a pool tile of its own, because left to wander a wader may
                // not enter the water in the time shown; halfway, each is sent to the dry far bank (x = kPenAMax.x), so the
                // burst shows it climb out too (a swimmer may otherwise stay in the pool the whole burst).
                if (_burstFrames == 0)
                    sendPenAAnimals([](int32_t i) {
                        return TileCoordsXY{ kPenAMin.x + 1 + (i % 2), kPenAMin.y + 1 + (i / 2) % 2 };
                    });
                if (_burstFrames == kBurstFrames / 2)
                    sendPenAAnimals([](int32_t i) { return TileCoordsXY{ kPenAMax.x, kPenAMin.y + 1 + (i % 2) }; });
                // Where each animal is and how deep the water under it, so a frame with one in the pool can be picked.
                std::string where;
                for (auto* a : EntityList<Animal>())
                {
                    const TileCoordsXY tile{ CoordsXY{ a->x, a->y } };
                    const auto depth = Zoo::EnclosureMapView{}.contents(tile).waterDepth;
                    where += " [" + std::to_string(tile.x) + "," + std::to_string(tile.y) + " water " + std::to_string(depth)
                        + " anim " + std::to_string(static_cast<int>(a->anim)) + "]";
                }
                Log("water burst " + std::to_string(_burstFrames) + ":" + where);
                SaveScreenshot(_outDir, "animalmove-water-" + std::to_string(_burstFrames++) + ".png");
                settle(kBurstGapTicks);
                _next--; // stay on this step until the burst is done
            }

            void blockedAnimal()
            {
                // The sim lets an encounter animal with no session go, so the game stands still while it is staged.
                gGamePaused |= GAME_PAUSED_NORMAL;
                if (auto* a = animal(_other))
                    a->state = Zoo::AnimalState::meeting;
                ZooAnimalOpen(_other);
                settle();
            }

            void captureBlocked()
            {
                auto* w = animalWindow(_other);
                if (w == nullptr)
                {
                    violation("the window of the animal in an encounter did not open");
                    return;
                }
                const auto* button = pickupButton(*w);
                if (button == nullptr || !button->flags.has(WidgetFlag::isDisabled))
                    violation("the pick-up button is enabled for an animal in an encounter");
                else if (button->tooltip != STR_ZOO_MOVE_BLOCKED_ENCOUNTER_TIP)
                    violation("the disabled button does not say why");
                else
                    _facts["blocked"] = { { "tooltip", button->tooltip } };
                LogWindowRect(*w, "animal window, pick-up disabled by an encounter");
                SaveScreenshot(_outDir, "animalmove-blocked.png");
                if (auto* a = animal(_other))
                    a->state = Zoo::AnimalState::idle;
                gGamePaused &= static_cast<uint8_t>(~GAME_PAUSED_NORMAL);
                settle(2);
            }

            // Shown, then hidden in one unbroken run, then shown again; it only jumps when it reappears (the drop) and
            // never while it is held or while it is shown.
            void check(const std::string& run, size_t first, size_t last, int32_t expectedJumps)
            {
                int32_t hiddenRuns = 0;
                int32_t jumps = 0;
                for (size_t i = first + 1; i < last; i++)
                {
                    const auto& a = _trace[i - 1];
                    const auto& b = _trace[i];
                    const auto step = std::abs(b.position.x - a.position.x) + std::abs(b.position.y - a.position.y);
                    const auto at = run + " tick " + std::to_string(b.tick);
                    if (a.shown && !b.shown)
                        hiddenRuns++;
                    if (!b.shown && step != 0)
                        violation(at + ": moved while held");
                    if (b.shown && !a.shown && step != 0)
                        jumps++;
                    if (b.shown && a.shown && step > kMaxStepPerTick)
                        violation(at + ": jumped " + std::to_string(step) + " units while shown");
                }
                if (hiddenRuns != 1)
                    violation(run + ": hidden in " + std::to_string(hiddenRuns) + " runs, expected 1");
                if (jumps != expectedJumps)
                    violation(run + ": " + std::to_string(jumps) + " jumps on reappearing, expected " + std::to_string(expectedJumps));
                _facts[run + "Run"] = { { "ticks", last - first }, { "hiddenRuns", hiddenRuns }, { "jumps", jumps } };
            }

            void finish()
            {
                std::ofstream csv(_outDir / "move-trace.csv");
                csv << "tick,x,y,z,shown,held\n";
                for (const auto& s : _trace)
                    csv << s.tick << ',' << s.position.x << ',' << s.position.y << ',' << s.position.z << ',' << s.shown << ','
                        << s.held << '\n';
                _facts["violations"] = _violations;
                _facts["samples"] = _trace.size();
                const auto path = _outDir / "move-trace.json";
                std::ofstream(path) << _facts.dump(2, ' ', false, json_t::error_handler_t::replace) << '\n';
                Log("wrote " + path.string() + " (" + std::to_string(_violations.size()) + " violations)");
                if (!_violations.empty())
                {
                    std::fflush(nullptr);
                    std::_Exit(2);
                }
                Log("done");
                QuitShowcase();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateMoveTour(std::filesystem::path outDir)
    {
        return std::make_unique<MoveTour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
