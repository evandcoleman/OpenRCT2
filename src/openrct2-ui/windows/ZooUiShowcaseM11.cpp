/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M11 care walk (plan step 12): start the game on a zoo park with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=m11. In the first pen with two or more animals it hires a vet (ScriptedParkBuilder, attach
 * mode) and shows the staff list's vet tab; the enclosure window with its trough drained; the vet at zoom 0, 1 and 2;
 * then one animal made ill, through the vet's whole treatment, and one let out of the pen, through the keeper's whole
 * recapture. The animal window is checked while ill, being treated, escaped, sedated and led home. A frame is saved
 * every few ticks into <dir>/treatment/ and <dir>/recapture/ with the actors' screen positions in <dir>/walk.json.
 * What the park lacks (an ill animal, an escapee, a dry trough) is staged and logged as staged. It exits 2 when a
 * line, caption or effect is missing.
 */

#include "../UiStringIds.h"
#include "../zoo/ZooUiStringIds.h"
#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/SpriteAudit.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/entity/StaffTypeRegistry.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/care/Care.h>
#include <openrct2/zoo/care/WaterSupply.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/presentation/EnclosureSummary.h>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        using Zoo::Animal;
        using Zoo::AnimalState;

        constexpr uint32_t kSettleTicks = 20;
        // Scrolling eases in over several frames: a view waits this long before its screenshot.
        constexpr uint32_t kViewSettleTicks = 60;
        constexpr uint32_t kMinAnimals = 2; // a patient and an escapee
        constexpr std::array<int8_t, 3> kZooms = { 0, 1, 2 };
        // The captures: a frame every few ticks from the staging to the end, then a few after it.
        constexpr uint32_t kFrameEveryTicks = 16;
        constexpr uint32_t kFramesAfterEnd = 4;
        constexpr uint32_t kMaxTreatmentTicks = 8000;
        constexpr uint32_t kMaxRecaptureTicks = 14000;
        constexpr uint32_t kMaxEscapeStartTicks = 8;
        // The lead screenshot is taken this far into the lead, once keeper and animal are clear of the darting spot.
        constexpr uint32_t kLeadShotTicks = 48;
        // An open window redraws every 16 ticks on its own, so a still taken on a state change waits for the redraw
        // the tour forces.
        constexpr uint32_t kShotDelayTicks = 2;
        // Windows stand at the right edge, clear of the scene.
        constexpr int32_t kWindowMargin = 8;
        constexpr int32_t kWindowTop = 40;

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

        json_t ScreenPos(const CoordsXYZ& world)
        {
            const auto at = WorldToScreen(world);
            return at ? json_t{ { "x", at->x }, { "y", at->y } } : json_t{};
        }

        class M11Tour final : public ITour
        {
        public:
            explicit M11Tour(std::filesystem::path outDir)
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
            std::vector<std::string> _staged;

            Zoo::EnclosureId _pen{ Zoo::EnclosureId::GetNull() };
            std::vector<TileCoordsXY> _penTiles;
            CoordsXYZ _penCentre{};
            EntityId _vet{ EntityId::GetNull() };
            EntityId _patient{ EntityId::GetNull() };
            EntityId _escapee{ EntityId::GetNull() };
            EntityId _keeper{ EntityId::GetNull() };
            TileCoordsXY _loose{};

            // A capture in progress (the treatment, then the recapture).
            struct Capture
            {
                std::string name;
                uint32_t ticks{};
                uint32_t frame{};
                uint32_t framesAfter{};
                bool ended{};
                json_t frames = json_t::array();
            };
            Capture _capture;
            uint32_t _totalBefore{};
            bool _sawTreated{};
            bool _sawSedated{};
            uint32_t _ledTicks{};

            // A still of the animal window due a few ticks after a state change, and the line it must show.
            struct PendingShot
            {
                std::string step;
                std::string line;
                uint32_t ticksLeft{};
            };
            std::optional<PendingShot> _shot;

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

            void record(const std::string& step, std::vector<std::string> lines)
            {
                _walk.push_back({ { "step", step }, { "lines", std::move(lines) } });
                SaveScreenshot(_outDir, "m11-" + step + ".png");
            }

            void buildSteps()
            {
                _steps = {
                    [this] { settle(); },
                    [this] { setUp(); },
                    [this] { openStaffList(); },
                    [this] { pressVetTab(); },
                    [this] { checkStaffList("staff-vets"); },
                    [this] { drainTrough(); },
                    [this] { checkDryTrough("enclosure-dry"); },
                };
                for (const auto zoom : kZooms)
                {
                    const auto step = "vet-z" + std::to_string(zoom);
                    _steps.push_back([this, zoom] { viewVet(zoom); });
                    _steps.push_back([this, step] { recordVet(step); });
                }
                const std::vector<std::function<void()>> rest = {
                    [this] { stageIllness(); },
                    [this] { checkIll("animal-ill"); },
                    [this] { startCapture("treatment"); },
                    [this] { captureTreatment(); },
                    [this] { stageEscape(); },
                    [this] { waitForEscape(); },
                    [this] { checkEscaped("animal-escaped"); },
                    [this] { startCapture("recapture"); },
                    [this] { captureRecapture(); },
                    [this] { finish(); },
                };
                _steps.insert(_steps.end(), rest.begin(), rest.end());
            }

            // ---- set-up ----

            // Whether a trough stands on one of `tiles`: the dry-trough step needs one to drain.
            static bool hasTrough(const std::vector<TileCoordsXY>& tiles)
            {
                for (const auto& trough : ZooStateNow().troughLevels)
                {
                    if (std::find(tiles.begin(), tiles.end(), trough.tile) != tiles.end())
                        return true;
                }
                return false;
            }

            // The first pen with kMinAnimals and a trough (the regenerated starter parks have pens without one); a vet
            // hired through the builder, as the player's hire would.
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
                    if (residents.size() >= kMinAnimals && hasTrough(enclosure.tiles))
                    {
                        _pen = enclosure.id;
                        _penTiles = enclosure.tiles;
                        _patient = residents[0];
                        _escapee = residents[1];
                        break;
                    }
                }
                if (_pen.IsNull())
                {
                    violation("set-up", "no pen with " + std::to_string(kMinAnimals) + " animals and a trough");
                    finish();
                    return;
                }
                if (const auto summary = Zoo::SummariseEnclosure(getGameState(), _pen))
                    _penCentre = summary->viewCentre;
                hireVet();
                settle();
            }

            void hireVet()
            {
                // Hired as in a no-money park so the hire cannot fail for cash; the park's own setting comes back.
                auto& flags = getGameState().park.flags;
                const bool hadNoMoney = flags.has(ParkFlag::noMoney);
                flags.set(ParkFlag::noMoney);
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                builder.vet();
                const auto result = builder.finish();
                flags.set(ParkFlag::noMoney, hadNoMoney);
                if (!result.success)
                    violation("set-up", "hiring a vet failed: " + result.error);
                for (auto* staff : EntityList<Staff>())
                {
                    if (staff->assignedStaffType == StaffType::vet)
                        _vet = staff->id;
                }
                if (_vet.IsNull())
                    violation("set-up", "no vet in the park after the hire");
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
                for (const auto cls : { WindowClass::zooAnimal, WindowClass::zooEnclosure, WindowClass::staffList })
                    GetWindowManager()->CloseByClass(cls);
            }

            // ---- the staff list ----

            void openStaffList()
            {
                closeAll();
                if (ContextOpenWindow(WindowClass::staffList) == nullptr)
                    violation("staff-vets", "the staff list did not open");
                settle();
            }

            // Presses the tab captioned (tooltip) with the vets' plural name, as a click would.
            void pressVetTab()
            {
                auto* w = Find(WindowClass::staffList);
                const auto* row = FindStaffTypeDescriptor(StaffType::vet);
                if (w == nullptr || row == nullptr)
                {
                    violation("staff-vets", "no staff list or no vet row");
                    return;
                }
                bool pressed = false;
                for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w->widgets.size()) && !pressed; i++)
                {
                    if (w->widgets[i].tooltip == row->pluralStringId && w->widgets[i].isVisible())
                    {
                        w->onMouseDown(i);
                        pressed = true;
                    }
                }
                if (!pressed)
                    violation("staff-vets", "no vet tab to press");
                settle();
            }

            // The vet tab is selected when the hire button reads the vet row's hire caption.
            void checkStaffList(const std::string& step)
            {
                std::vector<std::string> lines;
                const auto* row = FindStaffTypeDescriptor(StaffType::vet);
                if (auto* w = Find(WindowClass::staffList); w != nullptr && row != nullptr)
                {
                    lines.push_back(LanguageGetString(row->pluralStringId));
                    for (const auto& widget : w->widgets)
                    {
                        if (widget.tooltip == STR_HIRE_STAFF_TIP)
                            lines.push_back(ZooWidgetCaption(widget));
                    }
                    if (!Contains(lines, LanguageGetString(row->hireStringId)))
                        violation(step, "the hire button does not read \"" + std::string(LanguageGetString(row->hireStringId)) + "\"");
                }
                record(step, lines);
            }

            // ---- the trough ----

            bool onPen(const TileCoordsXY& tile) const
            {
                return std::find(_penTiles.begin(), _penTiles.end(), tile) != _penTiles.end();
            }

            void drainTrough()
            {
                closeAll();
                uint32_t drained = 0;
                for (auto& trough : ZooStateNow().troughLevels)
                {
                    if (onPen(trough.tile))
                    {
                        trough.level = 0;
                        drained++;
                    }
                }
                if (drained == 0)
                    violation("enclosure-dry", "no trough in the pen");
                else
                    stage(std::to_string(drained) + " trough(s) drained");
                if (ZooEnclosureOpen(_pen) == nullptr)
                    violation("enclosure-dry", "no enclosure window");
                MoveToRightEdge(Find(WindowClass::zooEnclosure));
                view(0, _penCentre);
            }

            void checkDryTrough(const std::string& step)
            {
                auto* w = Find(WindowClass::zooEnclosure);
                const auto lines = w != nullptr ? ZooEnclosureWindowText(*w) : std::vector<std::string>{};
                if (const auto summary = Zoo::SummariseEnclosure(getGameState(), _pen); summary && summary->troughs > 0)
                {
                    const auto dry = FormatStringID(
                        STR_ZOO_ENCLOSURE_TROUGHS_DRY, static_cast<uint16_t>(summary->troughs), static_cast<uint16_t>(0));
                    if (!Contains(lines, dry))
                        violation(step, "no dry-trough line reading \"" + dry + "\"");
                }
                record(step, lines);
                // Filled again so the keeper's refill does not run through the captures that follow.
                for (auto& trough : ZooStateNow().troughLevels)
                {
                    if (onPen(trough.tile))
                        trough.level = Zoo::kTroughCapacityDrinks;
                }
                stage("trough(s) refilled after the check");
                closeAll();
            }

            // ---- the vet ----

            void viewVet(int8_t zoom)
            {
                const auto* vet = GetStaff(_vet);
                if (vet == nullptr)
                {
                    violation("vet", "no vet to look at");
                    return;
                }
                view(zoom, vet->getLocation());
            }

            void recordVet(const std::string& step)
            {
                const auto* vet = GetStaff(_vet);
                record(step, {});
                if (vet != nullptr)
                    _walk.back()["vet"] = ScreenPos(vet->getLocation());
            }

            // ---- the treatment ----

            void openAnimal(EntityId id, const std::string& step)
            {
                GetWindowManager()->CloseByClass(WindowClass::zooAnimal);
                if (ZooAnimalOpen(id) == nullptr)
                    violation(step, "no animal window for " + std::to_string(id.ToUnderlying()));
                MoveToRightEdge(Find(WindowClass::zooAnimal));
            }

            std::vector<std::string> animalText()
            {
                auto* w = Find(WindowClass::zooAnimal);
                return w != nullptr ? ZooAnimalWindowText(*w) : std::vector<std::string>{};
            }

            void expectLine(const std::string& step, const std::vector<std::string>& lines, const std::string& line)
            {
                if (!Contains(lines, line))
                    violation(step, "no line reading \"" + line + "\"");
            }

            // The patient falls ill; the pen's others are made healthy so it is the vet's only patient.
            void stageIllness()
            {
                for (auto* animal : EntityList<Animal>())
                {
                    if (animal->enclosure == _pen && animal->id != _patient && animal->condition != Zoo::AnimalCondition::none)
                    {
                        animal->condition = Zoo::AnimalCondition::none;
                        stage("animal " + std::to_string(animal->id.ToUnderlying()) + " made healthy");
                    }
                }
                auto* patient = GetAnimal(_patient);
                if (patient == nullptr)
                {
                    violation("animal-ill", "the patient is gone");
                    return;
                }
                patient->condition = Zoo::AnimalCondition::ill;
                patient->conditionDays = 1;
                stage("animal " + std::to_string(_patient.ToUnderlying()) + " ill, day 2");
                openAnimal(_patient, "animal-ill");
                view(0, _penCentre);
            }

            void checkIll(const std::string& step)
            {
                const auto lines = animalText();
                if (const auto* patient = GetAnimal(_patient); patient != nullptr && patient->state != AnimalState::beingTreated)
                    expectLine(step, lines, FormatStringID(STR_ZOO_ANIMAL_CONDITION_ILL, static_cast<uint16_t>(patient->conditionDays + 1)));
                record(step, lines);
                _totalBefore = ZooStateNow().careTotals.treatments;
            }

            void startCapture(const std::string& name)
            {
                _capture = Capture{ name };
                std::error_code ec;
                std::filesystem::create_directories(_outDir / name, ec);
            }

            // Saves a frame every kFrameEveryTicks with the actors' screen positions and states; true once the capture
            // has its frames after the end.
            bool captureFrame(const std::vector<std::pair<std::string, const EntityBase*>>& actors)
            {
                if (_capture.ticks++ % kFrameEveryTicks != 0)
                    return false;
                char name[32];
                std::snprintf(name, sizeof(name), "frame-%03u.png", _capture.frame++);
                SaveScreenshot(_outDir / _capture.name, name);
                json_t entry = { { "frame", name }, { "tick", _capture.ticks - 1 } };
                for (const auto& [role, entity] : actors)
                    entry[role] = entity != nullptr ? ScreenPos(entity->getLocation()) : json_t{};
                _capture.frames.push_back(std::move(entry));
                return _capture.ended && ++_capture.framesAfter > kFramesAfterEnd;
            }

            void endCapture()
            {
                _walk.push_back({ { "step", _capture.name }, { "frames", _capture.frames } });
                _next++;
            }

            void queueShot(std::string step, std::string line)
            {
                Drawing::GfxInvalidateScreen();
                _shot = PendingShot{ std::move(step), std::move(line), kShotDelayTicks };
            }

            // The window's text is read fresh (ZooAnimalWindowText prepares it); the still shows the forced redraw.
            void takeShotIfDue()
            {
                if (!_shot.has_value() || _shot->ticksLeft-- > 0)
                    return;
                const auto lines = animalText();
                expectLine(_shot->step, lines, _shot->line);
                record(_shot->step, lines);
                _shot.reset();
            }

            // Every tick until the vet has treated the patient and walked out, then a few frames more.
            void captureTreatment()
            {
                _next--; // stay on this step
                const auto* patient = GetAnimal(_patient);
                const auto* vet = GetStaff(_vet);
                if (patient == nullptr || vet == nullptr)
                {
                    violation("treatment", "the patient or the vet is gone");
                    endCapture();
                    return;
                }
                if (!_sawTreated && patient->state == AnimalState::beingTreated)
                {
                    _sawTreated = true;
                    if (patient->carerId != _vet)
                        violation("animal-treated", "the patient's carer is not the vet");
                    queueShot("animal-treated", LanguageGetString(STR_ZOO_ANIMAL_CONDITION_TREATED));
                }
                takeShotIfDue();
                if (!_capture.ended && ZooStateNow().careTotals.treatments > _totalBefore && vet->state != PeepState::tendingEnclosure)
                {
                    _capture.ended = true;
                    if (!_sawTreated)
                        violation("treatment", "treated without the being-treated line seen");
                    if (patient->condition != Zoo::AnimalCondition::none)
                        violation("treatment", "the patient is still ill after its treatment");
                }
                if (captureFrame({ { "patient", patient }, { "vet", vet } }))
                {
                    endCapture();
                    return;
                }
                if (!_capture.ended && _capture.ticks > kMaxTreatmentTicks)
                {
                    violation("treatment", "no treatment within " + std::to_string(kMaxTreatmentTicks) + " ticks");
                    endCapture();
                }
            }

            // ---- the recapture ----

            // The escapee is put down on the grass east of its pen and told where home is, as an animal that got out
            // through a gap would be (RecaptureTests' letOneOut).
            void stageEscape()
            {
                closeAll();
                auto* animal = GetAnimal(_escapee);
                if (animal == nullptr || _penTiles.empty())
                {
                    violation("animal-escaped", "the escapee is gone");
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
                    return;
                }
                _loose = *looseTile;
                const auto centre = _loose.toCoordsXY().toTileCentre();
                animal->moveTo({ centre, TileElementHeight(centre) });
                animal->enclosure = Zoo::EnclosureId::GetNull();
                animal->homeTile = _penTiles[_penTiles.size() / 2];
                ZooStateNow().enclosuresDirty = true;
                stage("animal " + std::to_string(_escapee.ToUnderlying()) + " let out at " + std::to_string(_loose.x) + ","
                      + std::to_string(_loose.y));
                _totalBefore = ZooStateNow().careTotals.recaptures;
                _capture.ticks = 0;
                const auto looseWorld = CoordsXYZ{ centre, TileElementHeight(centre) };
                view(0, { (looseWorld.x + _penCentre.x) / 2, (looseWorld.y + _penCentre.y) / 2, _penCentre.z });
            }

            void waitForEscape()
            {
                const auto* animal = GetAnimal(_escapee);
                if (animal != nullptr && animal->state == AnimalState::unhoused)
                {
                    openAnimal(_escapee, "animal-escaped");
                    settle();
                    return;
                }
                if (++_capture.ticks > kMaxEscapeStartTicks + kViewSettleTicks)
                {
                    violation("animal-escaped", "the animal let out never counted as escaped");
                    return;
                }
                _next--;
            }

            void checkEscaped(const std::string& step)
            {
                const auto lines = animalText();
                if (const auto* animal = GetAnimal(_escapee); animal != nullptr && animal->state == AnimalState::unhoused)
                {
                    expectLine(
                        step, lines,
                        FormatStringID(
                            STR_ZOO_ANIMAL_ESCAPED_DAY, static_cast<uint16_t>(animal->escapedDays + 1),
                            static_cast<uint16_t>(Zoo::kEscapeDeadlineDays)));
                }
                record(step, lines);
            }

            // Every tick until the keeper has darted the escapee, led it home and let it go, then a few frames more.
            void captureRecapture()
            {
                _next--; // stay on this step
                const auto* animal = GetAnimal(_escapee);
                if (animal == nullptr)
                {
                    violation("recapture", "the escapee is gone");
                    endCapture();
                    return;
                }
                if (const auto* carer = GetStaff(animal->carerId); carer != nullptr)
                    _keeper = carer->id;
                if (!_sawSedated && animal->state == AnimalState::sedated)
                {
                    _sawSedated = true;
                    queueShot("animal-sedated", LanguageGetString(STR_ZOO_ANIMAL_ESCAPED_SEDATED));
                }
                if (animal->state == AnimalState::led && _ledTicks++ == kLeadShotTicks)
                    queueShot("lead", LanguageGetString(STR_ZOO_ANIMAL_ESCAPED_LED));
                takeShotIfDue();
                const bool home = animal->enclosure == _pen && !animal->isInCare() && animal->state != AnimalState::unhoused;
                if (!_capture.ended && home && ZooStateNow().careTotals.recaptures > _totalBefore)
                {
                    _capture.ended = true;
                    if (!_sawSedated)
                        violation("recapture", "home without the sedated line seen");
                    if (_ledTicks <= kLeadShotTicks)
                        violation("recapture", "home after a lead of " + std::to_string(_ledTicks) + " ticks");
                }
                if (captureFrame({ { "animal", animal }, { "keeper", GetStaff(_keeper) } }))
                {
                    endCapture();
                    return;
                }
                if (!_capture.ended && _capture.ticks > kMaxRecaptureTicks)
                {
                    violation("recapture", "not home within " + std::to_string(kMaxRecaptureTicks) + " ticks");
                    endCapture();
                }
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

    std::unique_ptr<ITour> CreateM11Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M11Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
