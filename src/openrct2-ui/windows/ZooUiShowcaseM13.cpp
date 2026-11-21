/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M13 walk (M13 step 8): start the game on Duckweed Common with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=m13, in either graphics mode. It
 *  - stages a keeper on each task (feeding, cleaning, refilling, recapturing) and a vet treating, opens the staff list
 *    and the staff window, and checks the action text the windows format (M13, D-2305);
 *  - lets one animal out and follows it through escaped, sedated and led home, checking the animal window's home and
 *    thought rows (D-2125, D-2306);
 *  - sends the keeper through the pen's gate and saves a frame every few ticks into <dir>/gate/, with the gate's
 *    screen position in <dir>/gate.json, for care_sheets.py --gate (D-2302);
 *  - opens every zoo window and park tab, then the title menu and the scenario list.
 * What the park lacks is staged and logged as staged. Run with ZOO_SPRITE_AUDIT=<file> to record the sprites each
 * stage draws. It exits 2 when a line, caption or effect is wrong or missing (RCT2-mode runs check the text only).
 */

#include "../zoo/ZooUiStringIds.h"
#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <deque>
#include <functional>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/SpriteAudit.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/peep/PeepActionFormat.h>
#include <openrct2/scenes/SceneManager.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/windows/Intent.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/presentation/EnclosureSummary.h>
#include <openrct2/zoo/presentation/GateDoor.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        using Zoo::Animal;
        using Zoo::AnimalState;

        constexpr uint32_t kSettleTicks = 20;
        // What LocalisationService returns for a string id no loaded language defines.
        constexpr std::string_view kUndefinedString = "(undefined string)";
        constexpr uint32_t kViewSettleTicks = 60;
        // A still of a staged state is taken this many ticks after staging, then the state is checked again.
        constexpr uint32_t kShotDelayTicks = 1;
        // Ticks a window needs to repaint after a state change before a still is taken.
        constexpr uint32_t kRepaintTicks = 3;
        constexpr uint32_t kMaxShotAttempts = 4;
        constexpr uint32_t kMinAnimals = 2;
        // Gate frames: every few ticks while the keeper is within this many units of the gate's centre.
        constexpr uint32_t kGateFrameEveryTicks = 2;
        constexpr int32_t kGateFrameRadius = 20;
        constexpr uint32_t kMaxGateFrames = 40;
        constexpr uint32_t kMaxGateTicks = 4000;
        constexpr uint32_t kMaxEscapeTicks = 16000;
        constexpr uint32_t kSceneTicks = 150;
        constexpr int32_t kWindowMargin = 8;
        constexpr int32_t kWindowTop = 40;
        constexpr int8_t kGateZoom = 0;
        constexpr uint32_t kPilesStaged = 3;

        Animal* GetAnimal(EntityId id)
        {
            return id.IsNull() ? nullptr : getGameState().entities.getEntity<Animal>(id);
        }

        Staff* GetStaff(EntityId id)
        {
            return id.IsNull() ? nullptr : getGameState().entities.getEntity<Staff>(id);
        }

        WindowBase* Find(WindowClass cls)
        {
            return GetWindowManager()->FindByClass(cls);
        }

        Zoo::ZooState& ZooStateNow()
        {
            return Zoo::GetZooState(getGameState());
        }

        bool Contains(const std::vector<std::string>& lines, const std::string& text)
        {
            return std::find(lines.begin(), lines.end(), text) != lines.end();
        }

        void MoveToRightEdge(WindowBase* w)
        {
            if (w != nullptr)
                WindowSetPosition(*w, { ContextGetWidth() - w->width - kWindowMargin, kWindowTop });
        }

        // The string id the staff window and the staff list put first in a staff member's action line.
        StringId ActionStringId(const Staff& staff)
        {
            Formatter ft;
            formatPeepActionTo(staff, ft);
            StringId id{};
            std::memcpy(&id, ft.Data(), sizeof(id));
            return id;
        }

        // A task to stage on a staff member, and what its action line must then read.
        struct TaskStage
        {
            const char* name;
            StaffType type;
            std::function<void(Staff&)> stage;
            StringId expected;
        };

        class M13Tour final : public ITour
        {
        public:
            explicit M13Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                std::error_code ec;
                std::filesystem::create_directories(_outDir / "gate", ec);
                _steps = {
                    [this] { settle(); },
                    [this] { setUp(); },
                };
                for (size_t i = 0; i < taskStages().size(); i++)
                    _steps.push_back([this, i] { stageTask(i); });
                const std::vector<std::function<void()>> rest = {
                    [this] { stageEscape(); },
                    [this] { waitForEscapeState(AnimalState::unhoused, "animal-escaped"); },
                    [this] { waitForEscapeState(AnimalState::sedated, "animal-sedated"); },
                    [this] { waitForEscapeState(AnimalState::led, "animal-led-home"); },
                    [this] { stageGateVisit(); },
                    [this] { captureGate(); },
                    [this] { sweepZooWindows(); },
                    [this] { openTitle(); },
                    [this] { openScenarioList(); },
                    [this] { finish(); },
                };
                _steps.insert(_steps.end(), rest.begin(), rest.end());
            }

            // One game tick. A running `_active` task is called each tick until it returns true; then the queue (steps a
            // step added), then the fixed steps. A step never edits the container its own function lives in.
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
                        _active = nullptr;
                    return;
                }
                if (!_queued.empty())
                {
                    const auto step = std::move(_queued.front());
                    _queued.pop_front();
                    step();
                    return;
                }
                if (_next < _steps.size())
                    _steps[_next++]();
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            std::deque<std::function<void()>> _queued;
            std::function<bool()> _active;
            size_t _next{};
            uint32_t _wait{ 60 };
            json_t _walk = json_t::array();
            std::vector<std::string> _violations;
            std::vector<std::string> _staged;

            Zoo::EnclosureId _pen{ Zoo::EnclosureId::GetNull() };
            std::vector<TileCoordsXY> _penTiles;
            std::optional<Zoo::ViewEdge> _gate;
            CoordsXYZ _penCentre{};
            EntityId _keeper{ EntityId::GetNull() };
            EntityId _vet{ EntityId::GetNull() };
            EntityId _escapee{ EntityId::GetNull() };
            uint32_t _waitedTicks{};
            uint32_t _gateTicks{};
            uint32_t _gateFrames{};
            bool _gateWentIn{};
            json_t _gateJson = json_t::array();

            // ---- plumbing ----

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

            // A staff still freezes the simulation while it is taken: the staged task lasts a tick or two, which is
            // shorter than a frame can take to repaint the window's label. Windows still update and draw while paused.
            static void setPaused(bool paused)
            {
                if (paused)
                    gGamePaused |= GAME_PAUSED_NORMAL;
                else
                    gGamePaused &= static_cast<uint8_t>(~GAME_PAUSED_NORMAL);
            }

            void stage(const std::string& what)
            {
                _staged.push_back(what);
                Log("staged " + what);
            }

            // Every line a step records must be real text: LocalisationService answers an unknown string id with
            // "(undefined string)", which is non-empty and so passes every other check.
            void record(const std::string& step, std::vector<std::string> lines)
            {
                for (const auto& line : lines)
                {
                    if (line.find(kUndefinedString) != std::string::npos)
                        violation(step, "a line reads \"" + line + "\"");
                }
                _walk.push_back({ { "step", step }, { "lines", std::move(lines) } });
                SaveScreenshot(_outDir, "m13-" + step + ".png");
            }

            void expectLine(const std::string& step, const std::vector<std::string>& lines, const std::string& line)
            {
                if (!Contains(lines, line))
                    violation(step, "no line reading \"" + line + "\"");
            }

            void rejectLine(const std::string& step, const std::vector<std::string>& lines, const std::string& line)
            {
                if (Contains(lines, line))
                    violation(step, "has the wrong line \"" + line + "\"");
            }

            void view(int8_t zoom, const CoordsXYZ& at)
            {
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ zoom }, false);
                    WindowScrollToLocation(*main, at);
                }
                settle(kViewSettleTicks);
            }

            void closeAll()
            {
                for (const auto cls : { WindowClass::zooAnimal, WindowClass::zooEnclosure, WindowClass::zooAnimalPlace,
                                        WindowClass::staffList, WindowClass::staff, WindowClass::peep, WindowClass::parkInformation,
                                        WindowClass::finances, WindowClass::research })
                    GetWindowManager()->CloseByClass(cls);
            }

            // ---- set-up ----

            void setUp()
            {
                for (const auto& enclosure : ZooStateNow().enclosures.all())
                {
                    std::vector<EntityId> residents;
                    for (auto* animal : EntityList<Animal>())
                    {
                        if (animal->enclosure == enclosure.id)
                            residents.push_back(animal->id);
                    }
                    if (residents.size() >= kMinAnimals && !enclosure.gates.empty())
                    {
                        _pen = enclosure.id;
                        _penTiles = enclosure.tiles;
                        _gate = enclosure.gates.front();
                        _escapee = residents[1];
                        break;
                    }
                }
                if (_pen.IsNull() || !_gate.has_value())
                {
                    violation("set-up", "no pen with " + std::to_string(kMinAnimals) + " animals and a gate");
                    finish();
                    return;
                }
                if (const auto summary = Zoo::SummariseEnclosure(getGameState(), _pen))
                    _penCentre = summary->viewCentre;
                hireStaff();
                settle();
            }

            // A keeper (the park's own, or hired) and a vet, hired as in a no-money park so the hire cannot fail.
            void hireStaff()
            {
                auto& flags = getGameState().park.flags;
                const bool hadNoMoney = flags.has(ParkFlag::noMoney);
                flags.set(ParkFlag::noMoney);
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                if (!hasStaff(StaffType::zookeeper))
                    builder.zookeeper();
                builder.vet();
                const auto result = builder.finish();
                flags.set(ParkFlag::noMoney, hadNoMoney);
                if (!result.success)
                    violation("set-up", "hiring staff failed: " + result.error);
                for (auto* staff : EntityList<Staff>())
                {
                    if (staff->assignedStaffType == StaffType::zookeeper && _keeper.IsNull())
                        _keeper = staff->id;
                    if (staff->assignedStaffType == StaffType::vet)
                        _vet = staff->id;
                }
                if (_keeper.IsNull() || _vet.IsNull())
                    violation("set-up", "no keeper or no vet after the hire");
            }

            static bool hasStaff(StaffType type)
            {
                for (auto* staff : EntityList<Staff>())
                {
                    if (staff->assignedStaffType == type)
                        return true;
                }
                return false;
            }

            // ---- the staff windows ----

            const std::vector<TaskStage>& taskStages() const
            {
                static const std::vector<TaskStage> stages = {
                    { "staff-idle", StaffType::zookeeper, [](Staff& s) { s.setState(PeepState::patrolling); },
                      STR_WALKING },
                    { "staff-feeding", StaffType::zookeeper, [](Staff& s) { s.setState(PeepState::feedingAnimals); },
                      STR_ZOO_STAFF_TASK_FEEDING },
                    { "staff-cleaning", StaffType::zookeeper,
                      [](Staff& s) { Zoo::PenVisit::Begin(s, Zoo::PenVisit::TaskKind::clean, Zoo::PenVisit::Step::task5); },
                      STR_ZOO_STAFF_TASK_CLEANING },
                    { "staff-refilling", StaffType::zookeeper,
                      [](Staff& s) { Zoo::PenVisit::Begin(s, Zoo::PenVisit::TaskKind::refill, Zoo::PenVisit::Step::task5); },
                      STR_ZOO_STAFF_TASK_REFILLING },
                    { "staff-recapturing", StaffType::zookeeper,
                      [](Staff& s) {
                          Zoo::PenVisit::Begin(s, Zoo::PenVisit::TaskKind::recapture, Zoo::PenVisit::Step::task5);
                      },
                      STR_ZOO_STAFF_TASK_RECAPTURING },
                    { "staff-treating", StaffType::vet,
                      [](Staff& s) { Zoo::PenVisit::Begin(s, Zoo::PenVisit::TaskKind::treat, Zoo::PenVisit::Step::task5); },
                      STR_ZOO_STAFF_TASK_TREATING },
                };
                return stages;
            }

            // Stages task `index` on its staff member, checks the action id the windows format, and (after the
            // staging has been drawn) the staff list and the staff window show it, with a still of each.
            void stageTask(size_t index)
            {
                const auto& task = taskStages()[index];
                auto* staff = GetStaff(task.type == StaffType::vet ? _vet : _keeper);
                if (staff == nullptr)
                {
                    violation(task.name, "no staff member to stage");
                    return;
                }
                closeAll();
                task.stage(*staff);
                stage(std::string(task.name) + " on staff " + std::to_string(staff->id.ToUnderlying()));
                if (ActionStringId(*staff) != task.expected)
                    violation(task.name, "the action line is string " + std::to_string(ActionStringId(*staff)) + ", not "
                                             + std::to_string(task.expected));
                const auto text = std::string(FormatStringID(ActionStringId(*staff)));
                if (text.empty())
                    violation(task.name, "the action line is empty");
                if (text.find(kUndefinedString) != std::string::npos)
                    violation(task.name, "the action line is an undefined string");
                if (task.expected != STR_WALKING && text == FormatStringID(STR_WALKING))
                    violation(task.name, "the action line still reads Walking");

                auto intent = Intent(WindowClass::peep);
                intent.PutExtra(INTENT_EXTRA_PEEP, staff);
                if (ContextOpenIntent(&intent) == nullptr)
                    violation(task.name, "the staff window did not open");
                ContextOpenWindow(WindowClass::staffList);
                _active = [this, index, id = staff->id, attempts = uint32_t{ 0 }, painted = false]() mutable {
                    return shootTask(index, id, attempts, painted);
                };
                setPaused(true);
                Drawing::GfxInvalidateScreen();
                _wait = kRepaintTicks;
            }

            // The still is taken only while the staged state still holds, and only after a repaint has had time to show
            // it: the first time the state holds the screen is invalidated and the state checked again after the wait.
            // Otherwise it is staged again. True when done.
            bool shootTask(size_t index, EntityId staffId, uint32_t& attempts, bool& painted)
            {
                const auto& task = taskStages()[index];
                auto* staff = GetStaff(staffId);
                if (staff != nullptr && ActionStringId(*staff) == task.expected)
                {
                    if (painted)
                    {
                        record(task.name, { std::string(FormatStringID(ActionStringId(*staff))) });
                        setPaused(false);
                        return true;
                    }
                    painted = true;
                    Drawing::GfxInvalidateScreen();
                    _wait = kRepaintTicks;
                    return false;
                }
                painted = false;
                if (++attempts >= kMaxShotAttempts || staff == nullptr)
                {
                    violation(task.name, "the staged state did not hold for a still");
                    setPaused(false);
                    return true;
                }
                task.stage(*staff);
                Drawing::GfxInvalidateScreen();
                _wait = kShotDelayTicks;
                return false;
            }

            // ---- the animal window ----

            std::vector<std::string> animalText()
            {
                auto* w = Find(WindowClass::zooAnimal);
                return w != nullptr ? ZooAnimalWindowText(*w) : std::vector<std::string>{};
            }

            void openAnimal(EntityId id, const std::string& step)
            {
                GetWindowManager()->CloseByClass(WindowClass::zooAnimal);
                if (ZooAnimalOpen(id) == nullptr)
                    violation(step, "no animal window for " + std::to_string(id.ToUnderlying()));
                MoveToRightEdge(Find(WindowClass::zooAnimal));
            }

            // Lets the second animal out east of the pen, where its keeper darts it, leads it home and lets it go.
            void stageEscape()
            {
                closeAll();
                // The keeper and vet are back on their rounds so the keeper can take the recapture.
                for (const auto id : { _keeper, _vet })
                {
                    if (auto* staff = GetStaff(id); staff != nullptr)
                        staff->stateReset();
                }
                auto* animal = GetAnimal(_escapee);
                if (animal == nullptr || _penTiles.empty())
                {
                    violation("animal-escaped", "the escapee is gone");
                    finish();
                    return;
                }
                std::vector<std::vector<TileCoordsXY>> allPens;
                for (const auto& e : ZooStateNow().enclosures.all())
                    allPens.push_back(e.tiles);
                const auto looseTile = FindLooseTileEast(_penTiles, allPens, [](const TileCoordsXY& tile) {
                    return MapIsLocationValid(tile.toCoordsXY().toTileCentre())
                        && MapGetSurfaceElementAt(tile.toCoordsXY().toTileCentre()) != nullptr;
                });
                if (!looseTile.has_value())
                {
                    violation("animal-escaped", "no free tile east of the pen to let the animal out on");
                    finish();
                    return;
                }
                const auto loose = *looseTile;
                const auto centre = loose.toCoordsXY().toTileCentre();
                animal->moveTo({ centre, TileElementHeight(centre) });
                animal->enclosure = Zoo::EnclosureId::GetNull();
                animal->homeTile = _penTiles[_penTiles.size() / 2];
                ZooStateNow().enclosuresDirty = true;
                stage("animal " + std::to_string(_escapee.ToUnderlying()) + " let out at " + std::to_string(loose.x) + ","
                      + std::to_string(loose.y));
                _waitedTicks = 0;
                view(0, { (centre.x + _penCentre.x) / 2, (centre.y + _penCentre.y) / 2, _penCentre.z });
            }

            // Polls every tick until the animal is in `state`, then checks its window's rows against the state.
            void waitForEscapeState(AnimalState state, const std::string& step)
            {
                _waitedTicks = 0;
                _active = [this, state, step, opened = false]() mutable {
                    const auto* animal = GetAnimal(_escapee);
                    if (animal == nullptr)
                    {
                        violation(step, "the escapee is gone");
                        setPaused(false);
                        return true;
                    }
                    if (animal->state != state)
                    {
                        if (!opened && ++_waitedTicks > kMaxEscapeTicks)
                        {
                            const auto tile = TileCoordsXY{ CoordsXY{ animal->x, animal->y } };
                            violation(
                                step,
                                "the animal never reached this state: it is " + std::to_string(static_cast<int>(animal->state))
                                    + " sub " + std::to_string(static_cast<int>(animal->subState)) + " at "
                                    + std::to_string(tile.x) + "," + std::to_string(tile.y) + " home "
                                    + std::to_string(animal->homeTile.x) + "," + std::to_string(animal->homeTile.y)
                                    + " enclosure " + std::to_string(animal->enclosure.ToUnderlying()));
                            return true;
                        }
                        if (opened)
                        {
                            setPaused(false);
                            violation(
                                step,
                                "the animal left the state before its still: it is now state " + std::to_string(static_cast<int>(animal->state))
                                    + " sub " + std::to_string(static_cast<int>(animal->subState)));
                            return true;
                        }
                        return false;
                    }
                    if (!opened)
                    {
                        // A keeper leads a darted animal off within a tick or two of the dart (D-3599 moved the keepers
                        // faster), shorter than the window takes to open and repaint: hold the simulation until the check.
                        setPaused(true);
                        openAnimal(_escapee, step);
                        opened = true;
                        Drawing::GfxInvalidateScreen();
                        _wait = kShotDelayTicks;
                        return false;
                    }
                    checkEscapeState(state, step);
                    setPaused(false);
                    return true;
                };
            }

            void checkEscapeState(AnimalState state, const std::string& step)
            {
                const auto lines = animalText();
                const auto penNumber = ZooEnclosureDisplayNumber(_pen);
                const auto none = FormatStringID(STR_ZOO_ANIMAL_HOME_NONE);
                const auto takenBack = FormatStringID(STR_ZOO_ANIMAL_HOME_TAKEN_BACK_PEN, penNumber);
                const auto thoughtsFor = [](StringId thought) {
                    return FormatStringID(STR_ZOO_ANIMAL_THOUGHTS, FormatStringID(thought).c_str());
                };
                switch (state)
                {
                    case AnimalState::unhoused:
                        expectLine(step, lines, none);
                        expectLine(step, lines, thoughtsFor(STR_ZOO_ANIMAL_THOUGHT_ESCAPED));
                        break;
                    case AnimalState::sedated:
                        expectLine(step, lines, takenBack);
                        expectLine(step, lines, thoughtsFor(STR_ZOO_ANIMAL_THOUGHT_SEDATED));
                        rejectLine(step, lines, none);
                        rejectLine(step, lines, thoughtsFor(STR_ZOO_ANIMAL_THOUGHT_ESCAPED));
                        break;
                    default:
                        expectLine(step, lines, takenBack);
                        expectLine(step, lines, thoughtsFor(STR_ZOO_ANIMAL_THOUGHT_LED_HOME));
                        rejectLine(step, lines, none);
                        rejectLine(step, lines, thoughtsFor(STR_ZOO_ANIMAL_THOUGHT_ESCAPED));
                        break;
                }
                record(step, lines);
            }

            // ---- the gate ----

            // Dung in the pen and the keeper on the gate's path tile, about to step through it.
            void stageGateVisit()
            {
                closeAll();
                auto* keeper = GetStaff(_keeper);
                if (keeper == nullptr || !_gate.has_value())
                {
                    violation("gate", "no keeper or no gate");
                    return;
                }
                uint32_t piles = 0;
                for (size_t i = 0; i < _penTiles.size() && piles < kPilesStaged; i += std::max<size_t>(1, _penTiles.size() / kPilesStaged))
                {
                    const auto centre = _penTiles[i].toCoordsXY().toTileCentre();
                    if (Zoo::Dung::create(getGameState(), { centre, TileElementHeight(centre) }, 0, 0) != nullptr)
                        piles++;
                }
                const TileCoordsXY pathTile{ _gate->pathTile.x, _gate->pathTile.y };
                const auto centre = pathTile.toCoordsXY().toTileCentre();
                keeper->moveTo({ centre, _gate->pathTile.z * kCoordsZStep });
                Zoo::PenVisit::Start(*keeper, *_gate, Zoo::PenVisit::TaskKind::clean);
                stage("keeper at the gate's path tile with " + std::to_string(piles) + " piles in the pen");
                _gateCentre = Zoo::GateDoor::EdgeCentre(pathTile.toCoordsXY(), static_cast<uint8_t>(_gate->edge));
                _gateWorld = { _gateCentre, _gate->pathTile.z * kCoordsZStep };
                _gateTicks = 0;
                _gateFrames = 0;
                _gateWentIn = false;
                view(kGateZoom, _gateWorld);
            }

            CoordsXY _gateCentre{};
            CoordsXYZ _gateWorld{};

            // One tick: a frame when the keeper (or a led animal) is near the gate, until the keeper is back out.
            void captureGate()
            {
                _active = [this] {
                    auto* keeper = GetStaff(_keeper);
                    if (keeper == nullptr || ++_gateTicks > kMaxGateTicks)
                    {
                        if (_gateFrames == 0)
                            violation("gate", "no frame was captured at the gate");
                        endGateCapture();
                        return true;
                    }
                    const auto at = keeper->getLocation();
                    const auto dx = at.x - _gateCentre.x;
                    const auto dy = at.y - _gateCentre.y;
                    const bool near = dx * dx + dy * dy <= kGateFrameRadius * kGateFrameRadius;
                    const bool visiting = keeper->state == PeepState::tendingEnclosure;
                    _gateWentIn = _gateWentIn || (visiting && near);
                    if (near && visiting && _gateTicks % kGateFrameEveryTicks == 0 && _gateFrames < kMaxGateFrames)
                        saveGateFrame(at);
                    // Done once the keeper has been through and is back out on the path.
                    if (_gateWentIn && !near && !visiting)
                    {
                        endGateCapture();
                        return true;
                    }
                    return false;
                };
            }

            void saveGateFrame(const CoordsXYZ& keeperAt)
            {
                char name[32];
                std::snprintf(name, sizeof(name), "gate/gate-%02u.png", _gateFrames);
                const auto actors = Zoo::GateDoor::CrossingActors();
                // The door level as the painter will have chosen it: nearest crossing actor to the gate's centre.
                const auto level = Zoo::GateDoor::LevelAt(nearestDistance(actors));
                SaveScreenshot(_outDir, name);
                _gateJson.push_back({ { "frame", _gateFrames },
                                      { "tick", _gateTicks },
                                      { "level", level },
                                      { "keeper", { { "x", keeperAt.x }, { "y", keeperAt.y } } } });
                _gateFrames++;
            }

            double nearestDistance(const std::vector<CoordsXY>& actors) const
            {
                double nearest = 1e9;
                for (const auto& actor : actors)
                {
                    const double dx = actor.x - _gateCentre.x;
                    const double dy = actor.y - _gateCentre.y;
                    nearest = std::min(nearest, std::sqrt(dx * dx + dy * dy));
                }
                return nearest;
            }

            void endGateCapture()
            {
                json_t gate = { { "frames", _gateJson } };
                if (const auto at = WorldToScreen(_gateWorld))
                    gate["gateScreen"] = { { "x", at->x }, { "y", at->y } };
                std::ofstream(_outDir / "gate.json") << gate.dump(2) << '\n';
                Log("gate frames " + std::to_string(_gateFrames));
                if (_gateFrames < Zoo::GateDoor::kOpen)
                    violation("gate", "only " + std::to_string(_gateFrames) + " frames captured");
                settle();
            }

            // ---- every zoo window ----

            void sweepZooWindows()
            {
                closeAll();
                // Each window opened over a plain view, one at a time; the stills are queued as further steps.
                struct Shot
                {
                    const char* name;
                    std::function<WindowBase*()> open;
                };
                const std::vector<Shot> shots = {
                    { "window-animal-place", [] { return ZooAnimalPlaceOpen(); } },
                    { "window-enclosure", [this] { return ZooEnclosureOpen(_pen); } },
                    { "window-animal", [this] { return ZooAnimalOpen(_escapee); } },
                    { "window-staff-list", [] { return ContextOpenWindow(WindowClass::staffList); } },
                    { "window-park", [] { return ContextOpenWindow(WindowClass::parkInformation); } },
                    { "window-objectives", [] { return ParkObjectiveOpen(); } },
                    { "window-finances", [] { return ContextOpenWindow(WindowClass::finances); } },
                    { "window-research", [] { return ContextOpenWindow(WindowClass::research); } },
                };
                std::vector<std::function<void()>> queued;
                for (const auto& shot : shots)
                {
                    queued.push_back([this, shot] {
                        closeAll();
                        auto* w = shot.open();
                        if (w == nullptr)
                            violation(shot.name, "the window did not open");
                        settle();
                    });
                    queued.push_back([this, shot] {
                        auto lines = animalText();
                        record(shot.name, std::move(lines));
                        settle(2);
                    });
                }
                _queued.insert(_queued.end(), queued.begin(), queued.end());
            }

            // ---- the title menu and the scenario list ----

            void openTitle()
            {
                closeAll();
                auto* sceneManager = GetContext()->GetSceneManager();
                sceneManager->setActiveScene(sceneManager->getTitleScene());
                settle(kSceneTicks);
                // A first run opens the changelog over the middle of the title scene, where the menu's buttons are.
                _queued.push_back([this] {
                    GetWindowManager()->CloseByClass(WindowClass::changelog);
                    settle();
                });
                _queued.push_back([this] {
                    if (Find(WindowClass::titleMenu) == nullptr)
                        violation("title-menu", "the title menu is not open");
                    if (Find(WindowClass::changelog) != nullptr)
                        violation("title-menu", "the changelog still covers the title menu");
                    record("title-menu", {});
                    settle(2);
                });
            }

            void openScenarioList()
            {
                if (ScenarioselectOpen([](std::string_view) {}) == nullptr)
                    violation("scenario-list", "the scenario list did not open");
                settle();
                _queued.push_back([this] {
                    record("scenario-list", {});
                    settle(2);
                });
            }

            void finish()
            {
                const json_t report = { { "steps", _walk }, { "staged", _staged }, { "violations", _violations } };
                const auto path = _outDir / "walk.json";
                std::ofstream(path) << report.dump(2, ' ', false, json_t::error_handler_t::replace) << '\n';
                Log("wrote " + path.string() + " (" + std::to_string(_violations.size()) + " violations)");
                if (!_violations.empty())
                {
                    // A developer tool's verdict: no orderly shutdown, so the exit code survives.
                    SpriteAudit::Flush();
                    std::fflush(nullptr);
                    std::_Exit(2);
                }
                Log("done");
                QuitShowcase();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM13Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M13Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
