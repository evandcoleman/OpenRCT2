/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The habitat info tour (D-3490): start the game on an m1 park (`zoo-sim scripted:m1-capybara --days 20 --save-park`)
 * with ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=habitat, in RCT2 mode. It adds a meerkat (which cannot live with
 * the capybaras) and RCT2's own tree, bush and flowers to the pen, then saves
 *  - `habitat-pen-overview.png` and `habitat-pen-habitat.png`: the pen window's two tabs;
 *  - `habitat-card-<species>.png`: the species card for the capybara, otter, penguin and kookaburra;
 *  and logs every row as text on `[zoo-ui-showcase]` lines.
 */

#include "ZooUiShowcaseTour.h"
#include "ZooWindows.h"

#include <functional>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kSettleTicks = 20;
        constexpr uint32_t kLoadTicks = 60;
        // Species the card is captured for: a plain pen species, a pool species, a shade and group species, and the birds,
        // whose compatibility group is the longest list of pen-mates.
        constexpr std::array<std::string_view, 5> kCardSpecies = {
            "zoo.animal.capybara",
            "zoo.animal.otter",
            "zoo.animal.humboldt_penguin",
            "zoo.animal.kookaburra",
            "zoo.animal.scarlet_macaw",
        };
        // Every species is loaded before the first card, so each card lists all the pen-mates it can.
        constexpr std::array<std::string_view, 9> kLoadedSpecies = {
            "zoo.animal.capybara",   "zoo.animal.otter",         "zoo.animal.humboldt_penguin",
            "zoo.animal.kookaburra", "zoo.animal.scarlet_macaw", "zoo.animal.flamingo",
            "zoo.animal.zebra",      "zoo.animal.meerkat",       "zoo.animal.giant_tortoise",
        };

        class HabitatTour final : public ITour
        {
        public:
            explicit HabitatTour(std::filesystem::path outDir)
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
                if (_next >= _steps.size())
                    return;
                _steps[_next++]();
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            size_t _next{};
            uint32_t _wait{ kLoadTicks };
            Zoo::EnclosureId _pen = Zoo::EnclosureId::GetNull();

            void settle()
            {
                Drawing::GfxInvalidateScreen();
                _wait = kSettleTicks;
            }

            static void logLines(const std::string& title, const std::vector<std::string>& lines)
            {
                Log(title);
                for (const auto& line : lines)
                    Log("  " + line);
            }

            void buildSteps()
            {
                _steps = {
                    [this] { buildPen(); },
                    [this] { openPenOverview(); },
                    [this] { SaveScreenshot(_outDir, "habitat-pen-overview.png"); },
                    [this] { openPenHabitat(); },
                    [this] { SaveScreenshot(_outDir, "habitat-pen-habitat.png"); },
                };
                for (size_t i = 0; i < kCardSpecies.size(); i++)
                {
                    _steps.push_back([this, i] { openCard(kCardSpecies[i]); });
                    _steps.push_back([this, i] {
                        auto name = std::string(kCardSpecies[i]);
                        name = name.substr(name.rfind('.') + 1);
                        SaveScreenshot(_outDir, "habitat-card-" + name + ".png");
                    });
                }
                _steps.push_back([] {
                    Log("done");
                    QuitShowcase();
                });
            }

            void buildPen()
            {
                const auto& enclosures = Zoo::GetZooState(getGameState()).enclosures.all();
                if (enclosures.empty())
                {
                    Log("FAIL no enclosure in this park");
                    QuitShowcase();
                    return;
                }
                _pen = enclosures.front().id;
                const auto tiles = enclosures.front().tiles;
                const auto at = [&tiles](size_t i) { return tiles[i % tiles.size()]; };

                auto& flags = getGameState().park.flags;
                const bool hadNoMoney = flags.has(ParkFlag::noMoney);
                flags.set(ParkFlag::noMoney);
                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                builder.animal(at(5), "zoo.animal.meerkat")
                    .scenery(at(9), "rct2.scenery_small.tcf")   // an RCT2 tree: foliage and shade
                    .scenery(at(14), "rct2.scenery_small.tsh0") // an RCT2 bush: foliage
                    .scenery(at(20), "rct2.scenery_small.tg1"); // RCT2 gardens: foliage
                for (const auto species : kLoadedSpecies)
                    GetContext()->GetObjectManager().LoadObject(species);
                const auto result = builder.finish();
                flags.set(ParkFlag::noMoney, hadNoMoney);
                if (!result.success)
                    Log("FAIL build: " + result.error);
                settle();
            }

            static void closeWindows()
            {
                auto* windowMgr = GetWindowManager();
                for (auto cls : { WindowClass::zooAnimalPlace, WindowClass::zooEnclosure })
                    windowMgr->CloseByClass(cls);
            }

            void openPenOverview()
            {
                auto* w = ZooEnclosureOpen(_pen);
                if (w != nullptr)
                    logLines("overview", ZooEnclosureWindowText(*w));
                settle();
            }

            void openPenHabitat()
            {
                auto* w = ZooEnclosureOpen(_pen);
                if (w == nullptr)
                    return;
                ZooEnclosureShowTab(*w, true);
                logLines("habitat tab", ZooEnclosureWindowText(*w));
                settle();
            }

            void openCard(std::string_view species)
            {
                closeWindows();
                auto& objects = GetContext()->GetObjectManager();
                if (objects.LoadObject(species) == nullptr)
                {
                    Log("FAIL cannot load " + std::string(species));
                    return;
                }
                const auto index = objects.GetLoadedObjectEntryIndex(species);
                auto* w = ZooAnimalPlaceOpen();
                if (w == nullptr)
                    return;
                ZooAnimalPlaceSelect(*w, index);
                logLines("card " + std::string(species), ZooAnimalPlaceCardText(*w));
                settle();
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateHabitatTour(std::filesystem::path outDir)
    {
        return std::make_unique<HabitatTour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
