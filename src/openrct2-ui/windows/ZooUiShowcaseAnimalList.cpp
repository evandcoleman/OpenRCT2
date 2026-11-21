/**
 * The animal list walk (D-3500): start the game with ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=alist on the m10
 * base park (zoo-sim scripted:m1-control --days 1). It builds a steel pen holding a pair of every species, stages
 * their welfare, health, hunger, age, sex and pregnancy so every stat column differs, opens the rides and stalls list
 * on its Animals tab and saves alist-welfare, alist-dropdown (the stat dropdown open), alist-age, alist-status and,
 * after one animal is sold, alist-after-sale (the list rebuilt on its periodic update). It logs the window's rectangle
 * for cropping. The process exits 2 if the tab is missing or a step cannot be staged.
 */

#include "ZooUiShowcaseTour.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/Input.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        using Zoo::Animal;

        constexpr uint32_t kSettleTicks = 20;
        // The m1 parks' pen area, as the m10 tour's.
        constexpr TileCoordsXY kPenMin{ 19, 12 };
        constexpr TileCoordsXY kPenMax{ 26, 18 };

        // RideList.cpp's widget indices (WindowRideListWidgetIdx): the fourth tab and the stat dropdown button.
        constexpr WidgetIndex kWidxAnimalsTab = 8;
        constexpr WidgetIndex kWidxStatButton = 13;
        constexpr int32_t kStatCount = 6;
        constexpr int32_t kStatAge = 3;
        constexpr int32_t kStatStatus = 5;

        constexpr uint8_t kMaxNeed = 255;
        constexpr uint8_t kNeedStep = 23;
        constexpr uint16_t kAdultAge = 400;
        constexpr uint16_t kJuvenileAge = 8;
        constexpr uint16_t kAgeStep = 90;
        constexpr uint16_t kLifespan = 1500;

        class AnimalListTour final : public ITour
        {
        public:
            explicit AnimalListTour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                _steps = {
                    [this] { build(); },
                    [this] { openTab(); },
                    [this] { capture("alist-welfare.png"); },
                    [this] { openDropdown(); },
                    [this] { capture("alist-dropdown.png"); },
                    [this] { chooseStat(kStatAge); },
                    [this] { capture("alist-age.png"); },
                    [this] { chooseStat(kStatStatus); },
                    [this] { capture("alist-status.png"); },
                    [this] { sellOne(); },
                    [this] { capture("alist-after-sale.png"); },
                    [] { QuitShowcase(); },
                };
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

            [[noreturn]] void fail(const std::string& text)
            {
                Log("VIOLATION " + text);
                std::fflush(nullptr);
                std::_Exit(2);
            }

            WindowBase& list()
            {
                auto* w = GetWindowManager()->FindByClass(WindowClass::rideList);
                if (w == nullptr)
                    fail("the rides and stalls list is not open");
                return *w;
            }

            void build()
            {
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                builder.fenceRect(kPenMin, kPenMax, "zoo.wall.fence_steel");
                const auto& species = Zoo::ScriptedParkBuilder::kSpeciesObjects;
                for (size_t i = 0; i < species.size(); i++)
                {
                    const auto x = kPenMin.x + 1 + static_cast<int32_t>(i);
                    builder.animal({ x, kPenMin.y + 2 }, species[i]).animal({ x, kPenMin.y + 4 }, species[i]);
                }
                const auto result = builder.finish();
                if (!result.success)
                    fail("build: " + result.error);
                stage();
                settle();
            }

            // Every animal gets its own welfare, health, hunger, age and sex; a few are juveniles, two are expecting.
            void stage()
            {
                uint32_t n = 0;
                for (auto* animal : EntityList<Animal>())
                {
                    animal->welfare = static_cast<uint8_t>(kMaxNeed - (n * kNeedStep) % kMaxNeed);
                    animal->health = static_cast<uint8_t>(kMaxNeed - ((n * 2 + 3) * kNeedStep) % kMaxNeed);
                    animal->fullness = static_cast<uint8_t>(kMaxNeed - ((n * 3 + 5) * kNeedStep) % kMaxNeed);
                    animal->lifespanDays = kLifespan;
                    animal->ageDays = n % 4 == 3 ? kJuvenileAge : static_cast<uint16_t>(kAdultAge + n * kAgeStep);
                    animal->sex = n % 2 == 0 ? Zoo::AnimalSex::female : Zoo::AnimalSex::male;
                    animal->litter = (n == 4 || n == 8) ? 1 : 0;
                    animal->pregnancyDays = animal->litter > 0 ? 30 : 0;
                    if (animal->litter > 0)
                        animal->sex = Zoo::AnimalSex::female;
                    n++;
                }
                Log("staged " + std::to_string(n) + " animals");
            }

            void openTab()
            {
                auto* w = RideListOpen();
                if (w == nullptr || w->widgets.size() <= static_cast<size_t>(kWidxStatButton)
                    || w->widgets[kWidxAnimalsTab].type != WidgetType::tab || !w->widgets[kWidxAnimalsTab].isVisible())
                    fail("the rides and stalls list has no Animals tab");
                w->onMouseUp(kWidxAnimalsTab);
                logRect();
                settle();
            }

            void openDropdown()
            {
                // The input handler keeps a dropdown open only while the widget that opened it is the pressed one.
                auto& w = list();
                gPressedWidget = WidgetRef{ w.classification, w.number, kWidxStatButton };
                w.onMouseDown(kWidxStatButton);
                settle();
            }

            void chooseStat(int32_t stat)
            {
                if (stat < 0 || stat >= kStatCount)
                    fail("no such stat");
                // Choosing a row closes the dropdown, as a click does.
                GetWindowManager()->CloseByClass(WindowClass::dropdown);
                list().onDropdown(kWidxStatButton, stat);
                settle();
            }

            void sellOne()
            {
                const auto* first = *EntityList<Animal>().begin();
                if (first == nullptr)
                    fail("no animal to sell");
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                const auto sold = builder.sellAnimal(first->id).finish();
                if (!sold.success)
                    fail("sale: " + sold.error);
                // The window rebuilds on its periodic update; the tour does not wait out a whole one.
                list().onPeriodicUpdate();
                settle();
            }

            void logRect()
            {
                const auto& w = list();
                char rect[96];
                std::snprintf(rect, sizeof(rect), "%dx%d+%d+%d", w.width, w.height, w.windowPos.x, w.windowPos.y);
                Log("window " + std::string(rect));
            }

            void capture(const std::string& name)
            {
                SaveScreenshot(_outDir, name);
                settle();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateAnimalListTour(std::filesystem::path outDir)
    {
        return std::make_unique<AnimalListTour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
