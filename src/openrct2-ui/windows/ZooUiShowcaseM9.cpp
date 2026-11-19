/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M9 walk (plan step 10): start the game on a zoo park with ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=m9.
 * In the first pen with a lifecycle species and three or more animals it shows the pen, the animal window of an
 * expecting female and of a juvenile, the enclosure window before and after its breeding switch is pressed, an
 * animal window's sell button and the sale, and the finance summary; then it brings the mother's birth forward to
 * the next day and saves frames across it into <dir>/birth/. What a park lacks (a pregnancy, a juvenile) is staged
 * on the animal and logged as staged. Every window's text goes to <dir>/walk.json with a screenshot. It exits 2 when
 * a line, caption or effect is missing.
 */

#include "../zoo/ZooUiStringIds.h"
#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/SpriteAudit.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/management/Finance.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/presentation/AnimalLifeSummary.h>
#include <openrct2/zoo/presentation/EnclosureSummary.h>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        using Zoo::Animal;
        using Zoo::AnimalObject;

        constexpr uint32_t kSettleTicks = 20;
        constexpr uint32_t kMinAnimals = 3; // a mother, a juvenile and one to sell
        // Staged state: a pregnancy part-way through, a juvenile a few days old.
        constexpr uint16_t kStagedJuvenileAge = 10;
        // The birth capture: a frame every few ticks while waiting for the birth, then a few after it.
        constexpr uint32_t kFrameEveryTicks = 16;
        constexpr uint32_t kFramesAfterBirth = 4;
        constexpr uint32_t kMaxBirthWaitTicks = 2 * 546;
        // A newborn starts where its mother stands (L6); the tour runs after the frame's game ticks, so allow two
        // ticks of her walking.
        constexpr int32_t kMaxNewbornOffset = 4;

        const AnimalObject* SpeciesOf(const Animal& animal)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
        }

        bool HasLifecycle(const Animal& animal)
        {
            const auto* species = SpeciesOf(animal);
            return species != nullptr && species->getSpecies().lifecycle.has_value() && animal.lifespanDays > 0;
        }

        Animal* GetAnimal(EntityId id)
        {
            return getGameState().entities.getEntity<Animal>(id);
        }

        WindowBase* Find(WindowClass cls)
        {
            return GetWindowManager()->FindByClass(cls);
        }

        // Presses the window's visible widget with `tooltip` (the sell button, the breeding checkbox) as a click
        // would; false when there is none.
        bool PressByTooltip(WindowClass cls, StringId tooltip)
        {
            auto* w = Find(cls);
            if (w == nullptr)
                return false;
            for (WidgetIndex i = 0; i < static_cast<WidgetIndex>(w->widgets.size()); i++)
            {
                if (w->widgets[i].tooltip == tooltip && w->widgets[i].isVisible())
                {
                    w->onMouseUp(i);
                    return true;
                }
            }
            return false;
        }

        bool Contains(const std::vector<std::string>& lines, const std::string& text)
        {
            return std::find(lines.begin(), lines.end(), text) != lines.end();
        }

        bool AnyContains(const std::vector<std::string>& lines, const std::string& part)
        {
            return std::any_of(lines.begin(), lines.end(), [&](const auto& line) { return line.find(part) != std::string::npos; });
        }

        money64 TradeColumn()
        {
            return getGameState().park.expenditureTable[0][EnumValue(ExpenditureType::animalTrade)];
        }

        class M9Tour final : public ITour
        {
        public:
            explicit M9Tour(std::filesystem::path outDir)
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
                // A step that moved the view captures only once it has eased in and stands still (as m10 does).
                if (_settling)
                {
                    if (!_still.tick())
                        return;
                    _settling = false;
                }
                if (_next < _steps.size())
                    _steps[_next++]();
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            size_t _next{};
            StillView _still;
            bool _settling{};
            uint32_t _wait{ 60 };
            json_t _walk = json_t::array();
            std::vector<std::string> _violations;
            std::vector<std::string> _staged;

            Zoo::EnclosureId _pen{ Zoo::EnclosureId::GetNull() };
            EntityId _mother{ EntityId::GetNull() };
            EntityId _young{ EntityId::GetNull() };
            EntityId _seller{ EntityId::GetNull() };

            // The sale, checked a step after the click (a window's action runs on the next tick).
            uint32_t _salesBefore{};
            money64 _tradeBefore{};
            money64 _saleValue{};

            // Birth capture.
            uint32_t _birthsBefore{};
            uint32_t _waited{};
            uint32_t _framesAfter{};
            uint32_t _frame{};
            bool _born{};

            void settle(uint32_t ticks = kSettleTicks)
            {
                Drawing::GfxInvalidateScreen();
                _wait = ticks;
                _still.reset();
                _settling = true;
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
                SaveScreenshot(_outDir, "m9-" + step + ".png");
            }

            void buildSteps()
            {
                _steps = {
                    [this] { settle(); },
                    [this] { pickAnimals(); },
                    [this] { record("pen", {}); },
                    [this] { openAnimal(_mother); },
                    [this] { checkExpecting("animal-expecting"); },
                    [this] { openAnimal(_young); },
                    [this] { checkJuvenile("animal-juvenile"); },
                    [this] { openEnclosure(); },
                    [this] { checkEnclosure("enclosure", true); },
                    [this] { pressBreeding(); },
                    [this] { checkEnclosure("enclosure-breeding-off", false); },
                    [this] { openAnimal(_seller); },
                    [this] { sell("animal-sell"); },
                    [this] { checkSale("animal-sell"); },
                    [this] { openFinances(); },
                    [this] { record("finances", {}); },
                    [this] { bringBirthForward(); },
                    [this] { captureBirth(); },
                    [this] { finish(); },
                };
            }

            // ---- set-up ----

            // The first pen with a lifecycle species and kMinAnimals of it: an adult female becomes the mother,
            // preferably one already expecting; a juvenile (or another animal, staged as one) the young; any other
            // the one sold.
            void pickAnimals()
            {
                for (const auto& enclosure : Zoo::GetZooState(getGameState()).enclosures.all())
                {
                    std::vector<Animal*> residents;
                    for (auto* animal : EntityList<Animal>())
                    {
                        if (animal->enclosure == enclosure.id && HasLifecycle(*animal))
                            residents.push_back(animal);
                    }
                    if (residents.size() >= kMinAnimals && pickFrom(residents))
                    {
                        _pen = enclosure.id;
                        break;
                    }
                }
                if (_pen.IsNull())
                {
                    violation("pick", "no pen with " + std::to_string(kMinAnimals) + " animals that age and an adult female");
                    finish();
                    return;
                }
                const auto* mother = GetAnimal(_mother);
                if (auto* main = WindowGetMain(); main != nullptr && mother != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    WindowScrollToLocation(*main, mother->getLocation());
                }
                settle();
            }

            bool pickFrom(const std::vector<Animal*>& residents)
            {
                const auto isAdultFemale = [](const Animal* a) {
                    return a->sex == Zoo::AnimalSex::female && a->lifeStage(SpeciesOf(*a)) != Zoo::LifeStage::juvenile;
                };
                auto mother = std::find_if(residents.begin(), residents.end(), [&](const Animal* a) {
                    return isAdultFemale(a) && a->isPregnant();
                });
                if (mother == residents.end())
                    mother = std::find_if(residents.begin(), residents.end(), isAdultFemale);
                if (mother == residents.end())
                    return false;
                std::vector<Animal*> others;
                for (auto* a : residents)
                {
                    if (a != *mother)
                        others.push_back(a);
                }
                auto young = std::find_if(others.begin(), others.end(), [](const Animal* a) {
                    return a->lifeStage(SpeciesOf(*a)) == Zoo::LifeStage::juvenile;
                });
                if (young == others.end())
                    young = others.begin();
                auto* seller = *young == others.front() ? others.back() : others.front();

                stageMother(**mother);
                stageJuvenile(**young);
                _mother = (*mother)->id;
                _young = (*young)->id;
                _seller = seller->id;
                return true;
            }

            void stageMother(Animal& mother)
            {
                if (mother.isPregnant())
                    return;
                const auto& params = *SpeciesOf(mother)->getSpecies().lifecycle;
                mother.litter = params.litterMin;
                mother.pregnancyDays = static_cast<uint16_t>(params.gestationDays / 2);
                stage(
                    "animal " + std::to_string(mother.id.ToUnderlying()) + " expecting " + std::to_string(mother.litter)
                    + ", " + std::to_string(mother.pregnancyDays) + " days in");
            }

            void stageJuvenile(Animal& young)
            {
                if (young.lifeStage(SpeciesOf(young)) == Zoo::LifeStage::juvenile)
                    return;
                young.litter = 0;
                young.pregnancyDays = 0;
                young.ageDays = kStagedJuvenileAge;
                stage("animal " + std::to_string(young.id.ToUnderlying()) + " aged " + std::to_string(kStagedJuvenileAge) + " days");
            }

            // ---- windows ----

            void openAnimal(EntityId id)
            {
                GetWindowManager()->CloseByClass(WindowClass::zooAnimal);
                if (ZooAnimalOpen(id) == nullptr)
                    violation("open", "no animal window for " + std::to_string(id.ToUnderlying()));
                settle();
            }

            std::vector<std::string> animalText()
            {
                auto* w = Find(WindowClass::zooAnimal);
                return w != nullptr ? ZooAnimalWindowText(*w) : std::vector<std::string>{};
            }

            void openEnclosure()
            {
                GetWindowManager()->CloseByClass(WindowClass::zooAnimal);
                if (ZooEnclosureOpen(_pen) == nullptr)
                    violation("open", "no enclosure window");
                settle();
            }

            std::vector<std::string> enclosureText()
            {
                auto* w = Find(WindowClass::zooEnclosure);
                return w != nullptr ? ZooEnclosureWindowText(*w) : std::vector<std::string>{};
            }

            // ---- checks ----

            void checkExpecting(const std::string& step)
            {
                const auto lines = animalText();
                const auto* mother = GetAnimal(_mother);
                if (mother != nullptr)
                {
                    const auto life = Zoo::SummariseAnimalLife(*mother, SpeciesOf(*mother), true);
                    const auto expecting = FormatStringID(
                        STR_ZOO_ANIMAL_EXPECTING, static_cast<uint16_t>(life.expectedYoung),
                        static_cast<uint16_t>(life.daysToBirth.value_or(0)));
                    if (!life.daysToBirth.has_value() || !Contains(lines, expecting))
                        violation(step, "no expecting line");
                }
                if (!AnyContains(lines, LanguageGetString(STR_ZOO_SEX_FEMALE)))
                    violation(step, "no life line for a female");
                record(step, lines);
            }

            void checkJuvenile(const std::string& step)
            {
                const auto lines = animalText();
                if (!AnyContains(lines, LanguageGetString(STR_ZOO_STAGE_JUVENILE)))
                    violation(step, "no juvenile life line");
                record(step, lines);
            }

            void checkEnclosure(const std::string& step, bool breeding)
            {
                const auto lines = enclosureText();
                if (const auto summary = Zoo::SummariseEnclosure(getGameState(), _pen))
                {
                    const auto animals = FormatStringID(
                        STR_ZOO_ENCLOSURE_ANIMALS_CAPACITY, static_cast<uint16_t>(summary->animals.size()),
                        static_cast<uint16_t>(summary->capacity), static_cast<uint16_t>(summary->juveniles));
                    if (!Contains(lines, animals))
                        violation(step, "no animals-of-capacity line");
                    if (summary->juveniles == 0)
                        violation(step, "the pen counts no juveniles");
                    if (summary->breedingAllowed != breeding)
                        violation(step, std::string("breeding is ") + (summary->breedingAllowed ? "on" : "off"));
                }
                const auto checkbox = std::string(breeding ? "[x] " : "[ ] ") + LanguageGetString(STR_ZOO_ENCLOSURE_BREEDING);
                if (!Contains(lines, checkbox))
                    violation(step, "no breeding checkbox reading \"" + checkbox + "\"");
                record(step, lines);
            }

            void pressBreeding()
            {
                if (!PressByTooltip(WindowClass::zooEnclosure, STR_ZOO_ENCLOSURE_BREEDING_TIP))
                    violation("enclosure-breeding-off", "no breeding checkbox to press");
                settle();
            }

            void sell(const std::string& step)
            {
                const auto lines = animalText();
                const auto* seller = GetAnimal(_seller);
                if (seller == nullptr)
                {
                    violation(step, "nothing to sell");
                    return;
                }
                const bool hasMoney = !getGameState().park.flags.has(ParkFlag::noMoney);
                const auto value = Zoo::SummariseAnimalLife(*seller, SpeciesOf(*seller), hasMoney).saleValue;
                const auto caption = hasMoney ? FormatStringID(STR_ZOO_SELL_ANIMAL, value)
                                              : std::string(LanguageGetString(STR_ZOO_SELL_ANIMAL_FREE));
                if (!Contains(lines, caption))
                    violation(step, "no sell button reading \"" + caption + "\"");
                record(step, lines);

                _salesBefore = Zoo::GetZooState(getGameState()).lifecycleTotals.sales;
                _tradeBefore = TradeColumn();
                _saleValue = value;
                if (!PressByTooltip(WindowClass::zooAnimal, STR_ZOO_SELL_ANIMAL_TIP))
                    violation(step, "no sell button to press");
                settle();
            }

            void checkSale(const std::string& step)
            {
                if (GetAnimal(_seller) != nullptr)
                    violation(step, "the animal is still in the park");
                if (Zoo::GetZooState(getGameState()).lifecycleTotals.sales != _salesBefore + 1)
                    violation(step, "no sale counted");
                const auto moved = TradeColumn() - _tradeBefore;
                if (moved != _saleValue)
                    violation(step, "animal trade moved by " + std::to_string(moved) + ", not " + std::to_string(_saleValue));
            }

            void openFinances()
            {
                GetWindowManager()->CloseByClass(WindowClass::zooAnimal);
                GetWindowManager()->CloseByClass(WindowClass::zooEnclosure);
                if (ContextOpenWindow(WindowClass::finances) == nullptr)
                    violation("finances", "the finance window did not open");
                settle();
            }

            // ---- the birth ----

            // The mother's pregnancy ends at the next day start; the view follows her.
            void bringBirthForward()
            {
                GetWindowManager()->CloseByClass(WindowClass::finances);
                auto* mother = GetAnimal(_mother);
                if (mother == nullptr || !mother->isPregnant())
                {
                    violation("birth", "the mother is gone or no longer expecting");
                    return;
                }
                const auto gestation = SpeciesOf(*mother)->getSpecies().lifecycle->gestationDays;
                if (mother->pregnancyDays + 1 < gestation)
                {
                    mother->pregnancyDays = static_cast<uint16_t>(gestation - 1);
                    stage("animal " + std::to_string(mother->id.ToUnderlying()) + " due at the next day start");
                }
                _birthsBefore = Zoo::GetZooState(getGameState()).lifecycleTotals.births;
                std::error_code ec;
                std::filesystem::create_directories(_outDir / "birth", ec);
                if (auto* main = WindowGetMain(); main != nullptr)
                    WindowScrollToLocation(*main, mother->getLocation());
            }

            // Runs every tick until the birth and a few frames after it, saving a frame every kFrameEveryTicks.
            void captureBirth()
            {
                _next--; // stay on this step
                const auto births = Zoo::GetZooState(getGameState()).lifecycleTotals.births;
                if (!_born && births > _birthsBefore)
                {
                    _born = true;
                    checkNewborn();
                }
                if (_waited++ % kFrameEveryTicks == 0)
                {
                    char name[32];
                    std::snprintf(name, sizeof(name), "frame-%03u.png", _frame++);
                    SaveScreenshot(_outDir / "birth", name);
                    logMother(name);
                    if (_born && ++_framesAfter > kFramesAfterBirth)
                    {
                        record("birth", {});
                        _next++;
                        return;
                    }
                }
                if (!_born && _waited > kMaxBirthWaitTicks)
                {
                    violation("birth", "no birth within " + std::to_string(kMaxBirthWaitTicks) + " ticks");
                    _next++;
                }
            }

            // Where the mother is on screen in a frame, and how many animals her pen holds: for cropping the frames.
            void logMother(const std::string& frame)
            {
                const auto* mother = GetAnimal(_mother);
                const auto at = mother != nullptr ? WorldToScreen(mother->getLocation()) : std::nullopt;
                uint32_t inPen = 0;
                for (const auto* animal : EntityList<Animal>())
                    inPen += animal->enclosure == _pen ? 1 : 0;
                Log(frame + ": mother at " + (at ? std::to_string(at->x) + "," + std::to_string(at->y) : std::string("off screen"))
                    + ", " + std::to_string(inPen) + " in the pen");
            }

            void checkNewborn()
            {
                const auto* mother = GetAnimal(_mother);
                const auto at = mother != nullptr ? mother->getLocation() : CoordsXYZ{};
                uint32_t newborns = 0;
                for (const auto* animal : EntityList<Animal>())
                {
                    if (animal->enclosure != _pen || animal->ageDays != 0 || animal->id == _young)
                        continue;
                    newborns++;
                    const auto pos = animal->getLocation();
                    const auto offset = std::abs(pos.x - at.x) + std::abs(pos.y - at.y);
                    Log("newborn " + std::to_string(animal->id.ToUnderlying()) + " " + std::to_string(offset) + " units from its mother");
                    if (offset > kMaxNewbornOffset)
                        violation("birth", "newborn " + std::to_string(animal->id.ToUnderlying()) + " appeared away from its mother");
                }
                if (newborns == 0)
                    violation("birth", "the birth was counted but no newborn is in the pen");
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

    std::unique_ptr<ITour> CreateM9Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M9Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
