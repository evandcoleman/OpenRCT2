/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M10 art walk (plan step 9): start the game on a scripted zoo park (m1-control) with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=m10. It plays a player's build on the running park (ScriptedParkBuilder, attach mode): a pen
 * with an adult and a juvenile of every species, and a 2x2 ring of every fence in its default colour and again in an
 * alternative one. Then at zoom 0, 1 and 2 it saves the pen, the fences and the keeper, and 8 frames of a walking
 * animal. <dir>/walk.json gives every animal's, fence block's and the keeper's screen position per screenshot, for
 * the 4x crops. It exits 2 when the build fails or the scene lacks something it should show.
 */

#include "ZooUiShowcaseTour.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/scenery/WallSetColourAction.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/SpriteAudit.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/WallSceneryEntry.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/WallElement.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>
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
        // Scrolling eases in over several frames: a view waits this long before its screenshot.
        constexpr uint32_t kViewSettleTicks = 60;
        constexpr uint16_t kStagedJuvenileAge = 10;

        // The m1 parks own every tile but the spawn's; their path loop and pen fill x 10..16, y 13..19.
        constexpr TileCoordsXY kPenMin{ 19, 12 };
        // One column per pen species from kPenMin.x + 1, in as many bands as the map's width needs, so a new species never
        // lands outside the fence or off the owned land (the m10 walk refused the giraffe at 27 when this was a fixed 26,
        // and the 14th species at x 33 on a 32-wide map when it was one band). A band is two animals a species apart,
        // kBandRows rows tall.
        constexpr int32_t kMaxPenColumns = 7;
        constexpr int32_t kBandRows = 5;
        constexpr int32_t kSpeciesCount = static_cast<int32_t>(Zoo::ScriptedParkBuilder::kSpeciesObjects.size());
        constexpr int32_t kPenColumns = std::min(kSpeciesCount, kMaxPenColumns);
        constexpr int32_t kPenBands = (kSpeciesCount + kMaxPenColumns - 1) / kMaxPenColumns;
        constexpr TileCoordsXY kPenMax{ kPenMin.x + kPenColumns, kPenMin.y + 2 + kBandRows * (kPenBands - 1) + 4 + 2 };
        constexpr int32_t kFenceColumn0 = 4;
        constexpr int32_t kFenceColumnStep = 4;
        constexpr int32_t kFenceRowDefault = 3;
        constexpr int32_t kFenceRowAlternative = 7;
        constexpr auto kAlternativeColour = Drawing::Colour::brightRed;

        constexpr std::array<std::string_view, 6> kFences = {
            "zoo.wall.fence_wood", "zoo.wall.fence_steel", "zoo.wall.fence_gate",
            "zoo.wall.fence_rope", "zoo.wall.fence_stone", "zoo.wall.fence_bamboo",
        };

        constexpr std::array<uint8_t, 3> kZooms = { 0, 1, 2 };
        constexpr uint32_t kWalkFrames = 8;
        constexpr uint32_t kWalkEveryTicks = 4;
        constexpr uint32_t kMaxWalkerWaitTicks = 400;
        // Ticks the view must stand still before the walk capture starts.
        constexpr uint32_t kViewStillTicks = 10;

        const AnimalObject* SpeciesOf(const Animal& animal)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
        }

        std::string SpeciesName(const Animal& animal)
        {
            const auto* species = SpeciesOf(animal);
            if (species == nullptr)
                return "unknown";
            const auto id = std::string(species->GetIdentifier());
            const auto dot = id.rfind('.');
            return dot == std::string::npos ? id : id.substr(dot + 1);
        }

        bool IsJuvenile(const Animal& animal)
        {
            return animal.lifeStage(SpeciesOf(animal)) == Zoo::LifeStage::juvenile;
        }

        bool InPen(const CoordsXY& pos)
        {
            const auto tile = TileCoordsXY(pos);
            return tile.x >= kPenMin.x && tile.x <= kPenMax.x && tile.y >= kPenMin.y && tile.y <= kPenMax.y;
        }

        TileCoordsXY FenceBlock(size_t fence, int32_t row)
        {
            return { kFenceColumn0 + static_cast<int32_t>(fence) * kFenceColumnStep, row };
        }

        // The corner the four tiles of a fence block share, at ground height.
        CoordsXYZ BlockCentre(const TileCoordsXY& min)
        {
            const CoordsXY corner{ (min.x + 1) * kCoordsXYStep, (min.y + 1) * kCoordsXYStep };
            return { corner, TileElementHeight(corner) };
        }

        CoordsXYZ TileCentre(const TileCoordsXY& tile)
        {
            const auto centre = tile.toCoordsXY().toTileCentre();
            return { centre, TileElementHeight(centre) };
        }

        Staff* FirstZookeeper()
        {
            for (auto* staff : EntityList<Staff>())
            {
                if (staff->assignedStaffType == StaffType::zookeeper)
                    return staff;
            }
            return nullptr;
        }

        std::optional<ScreenCoordsXY> MainViewPos()
        {
            const auto* main = WindowGetMain();
            return main != nullptr && main->viewport != nullptr ? std::optional(main->viewport->viewPos) : std::nullopt;
        }

        json_t ScreenPos(const CoordsXYZ& world)
        {
            const auto at = WorldToScreen(world);
            return at ? json_t{ { "x", at->x }, { "y", at->y } } : json_t(nullptr);
        }

        class M10Tour final : public ITour
        {
        public:
            explicit M10Tour(std::filesystem::path outDir)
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

            // The walk sequence at the current zoom.
            EntityId _walker{ EntityId::GetNull() };
            uint32_t _waited{};
            uint32_t _frame{};
            json_t _walkFrames = json_t::array();
            std::optional<ScreenCoordsXY> _walkView;
            uint32_t _stillTicks{};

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

            void buildSteps()
            {
                _steps = {
                    [this] { buildShowcase(); },
                    [this] { checkShowcase(); },
                };
                for (const auto zoom : kZooms)
                {
                    const auto z = "-z" + std::to_string(zoom);
                    _steps.push_back([this, zoom] { view(zoom, penCentre()); });
                    _steps.push_back([this, z] { recordPen("pen" + z); });
                    _steps.push_back([this, zoom] { view(zoom, fenceCentre()); });
                    _steps.push_back([this, z] { recordFences("fences" + z); });
                    _steps.push_back([this, zoom] { viewKeeper(zoom); });
                    _steps.push_back([this, z] { recordKeeper("keeper" + z); });
                    _steps.push_back([this, zoom] { startWalk(zoom); });
                    _steps.push_back([this, z] { captureWalk("walk" + z); });
                }
                _steps.push_back([this] { finish(); });
            }

            // ---- the build: a player's, on the running park ----

            void buildShowcase()
            {
                // Built as in a no-money park, so the build neither runs out of cash nor leaves cost labels floating
                // over the scene; the park's own setting comes back afterwards.
                auto& flags = getGameState().park.flags;
                const bool hadNoMoney = flags.has(ParkFlag::noMoney);
                flags.set(ParkFlag::noMoney);
                stage("built with no money");

                Zoo::ScriptedParkBuilder builder(getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                // Steel holds every species (barrierStrength, D-1409); wood does not hold a tortoise or a zebra.
                builder.fenceRect(kPenMin, kPenMax, kFences[1]);
                const auto& species = Zoo::ScriptedParkBuilder::kSpeciesObjects;
                for (size_t i = 0; i < species.size(); i++)
                {
                    const auto x = kPenMin.x + 1 + static_cast<int32_t>(i) % kMaxPenColumns;
                    const auto y = kPenMin.y + 2 + kBandRows * (static_cast<int32_t>(i) / kMaxPenColumns);
                    builder.animal({ x, y }, species[i]).animal({ x, y + 2 }, species[i]);
                }
                for (size_t i = 0; i < kFences.size(); i++)
                {
                    for (const auto row : { kFenceRowDefault, kFenceRowAlternative })
                    {
                        const auto min = FenceBlock(i, row);
                        builder.fenceRect(min, { min.x + 1, min.y + 1 }, kFences[i]);
                    }
                }
                const auto result = builder.finish();
                if (!result.success)
                    violation("build", result.error);
                paintAlternativeRow();
                flags.set(ParkFlag::noMoney, hadNoMoney);
                stageJuveniles();
                settle();
            }

            // The second fence row gets the alternative colour through the action a player's paint click runs.
            void paintAlternativeRow()
            {
                for (size_t i = 0; i < kFences.size(); i++)
                {
                    const auto min = FenceBlock(i, kFenceRowAlternative);
                    for (int32_t y = min.y; y <= min.y + 1; y++)
                        for (int32_t x = min.x; x <= min.x + 1; x++)
                            paintTile({ x, y });
                }
            }

            void paintTile(const TileCoordsXY& tile)
            {
                std::vector<CoordsXYZD> walls;
                for (const auto* wall : TileElementsView<WallElement>(tile))
                {
                    const auto* entry = wall->getEntry();
                    if (entry != nullptr && entry->flags.has(WallSceneryFlag::hasPrimaryColour))
                        walls.push_back({ tile.toCoordsXY(), wall->getBaseZ(), wall->getDirection() });
                }
                for (const auto& at : walls)
                {
                    auto action = GameActions::WallSetColourAction(
                        at, kAlternativeColour, Drawing::Colour::black, Drawing::Colour::black);
                    const auto result = GameActions::Execute(&action, getGameState());
                    if (result.error != GameActions::Status::ok)
                        violation(
                            "build", "could not paint the wall at " + std::to_string(tile.x) + "," + std::to_string(tile.y));
                }
            }

            // The second animal of each species becomes a few days old (staged, as the M9 walk stages its juvenile).
            void stageJuveniles()
            {
                std::vector<ObjectEntryIndex> seen;
                for (auto* animal : EntityList<Animal>())
                {
                    if (!InPen(animal->getLocation()))
                        continue;
                    if (std::find(seen.begin(), seen.end(), animal->speciesIndex) == seen.end())
                    {
                        seen.push_back(animal->speciesIndex);
                        continue;
                    }
                    animal->litter = 0;
                    animal->pregnancyDays = 0;
                    animal->ageDays = kStagedJuvenileAge;
                    stage(SpeciesName(*animal) + " " + std::to_string(animal->id.ToUnderlying()) + " aged "
                          + std::to_string(kStagedJuvenileAge) + " days");
                }
            }

            // ---- checks ----

            void checkShowcase()
            {
                for (const auto& id : Zoo::ScriptedParkBuilder::kSpeciesObjects)
                {
                    bool adult = false;
                    bool juvenile = false;
                    for (const auto* animal : EntityList<Animal>())
                    {
                        const auto* species = SpeciesOf(*animal);
                        if (species == nullptr || species->GetIdentifier() != id || !InPen(animal->getLocation()))
                            continue;
                        (IsJuvenile(*animal) ? juvenile : adult) = true;
                    }
                    if (!adult || !juvenile)
                        violation("pen", std::string(id) + " lacks " + (adult ? "a juvenile" : "an adult"));
                }
                if (FirstZookeeper() == nullptr)
                    violation("keeper", "no zookeeper in the park");
                for (size_t i = 0; i < kFences.size(); i++)
                {
                    checkFenceColours(FenceBlock(i, kFenceRowDefault), false);
                    checkFenceColours(FenceBlock(i, kFenceRowAlternative), true);
                }
            }

            void checkFenceColours(const TileCoordsXY& min, bool alternative)
            {
                uint32_t walls = 0;
                for (int32_t y = min.y; y <= min.y + 1; y++)
                    for (int32_t x = min.x; x <= min.x + 1; x++)
                        for (const auto* wall : TileElementsView<WallElement>(TileCoordsXY{ x, y }))
                        {
                            walls++;
                            const auto* entry = wall->getEntry();
                            if (entry == nullptr || !entry->flags.has(WallSceneryFlag::hasPrimaryColour))
                                continue;
                            const auto want = alternative ? kAlternativeColour
                                                          : entry->defaultPrimaryColour.value_or(Drawing::Colour::black);
                            if (wall->getPrimaryColour() != want)
                                violation("fences", "wall at " + std::to_string(x) + "," + std::to_string(y) + " has colour "
                                              + std::to_string(EnumValue(wall->getPrimaryColour())));
                        }
                if (walls != 8)
                    violation("fences", "block at " + std::to_string(min.x) + "," + std::to_string(min.y) + " has "
                                  + std::to_string(walls) + " walls, not 8");
            }

            // ---- views ----

            static CoordsXYZ penCentre()
            {
                return TileCentre({ (kPenMin.x + kPenMax.x) / 2, (kPenMin.y + kPenMax.y) / 2 });
            }

            static CoordsXYZ fenceCentre()
            {
                const auto first = BlockCentre(FenceBlock(0, kFenceRowDefault));
                const auto last = BlockCentre(FenceBlock(kFences.size() - 1, kFenceRowAlternative));
                return { (first.x + last.x) / 2, (first.y + last.y) / 2, first.z };
            }

            void view(uint8_t zoom, const CoordsXYZ& at)
            {
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ static_cast<int8_t>(zoom) }, false);
                    WindowScrollToLocation(*main, at);
                }
                settle(kViewSettleTicks);
            }

            void viewKeeper(uint8_t zoom)
            {
                const auto* keeper = FirstZookeeper();
                if (keeper == nullptr)
                    return;
                view(zoom, keeper->getLocation());
            }

            void save(const std::string& step, json_t positions)
            {
                positions["step"] = step;
                _walk.push_back(std::move(positions));
                SaveScreenshot(_outDir, "m10-" + step + ".png");
            }

            void recordPen(const std::string& step)
            {
                json_t animals = json_t::array();
                for (const auto* animal : EntityList<Animal>())
                {
                    if (!InPen(animal->getLocation()))
                        continue;
                    animals.push_back({ { "species", SpeciesName(*animal) },
                                        { "stage", IsJuvenile(*animal) ? "juvenile" : "adult" },
                                        { "id", animal->id.ToUnderlying() },
                                        { "at", ScreenPos(animal->getLocation()) } });
                }
                save(step, { { "animals", animals } });
            }

            void recordFences(const std::string& step)
            {
                json_t blocks = json_t::array();
                for (size_t i = 0; i < kFences.size(); i++)
                {
                    for (const auto row : { kFenceRowDefault, kFenceRowAlternative })
                    {
                        blocks.push_back({ { "fence", kFences[i] },
                                           { "colour", row == kFenceRowDefault ? "default" : "alternative" },
                                           { "at", ScreenPos(BlockCentre(FenceBlock(i, row))) } });
                    }
                }
                save(step, { { "fences", blocks } });
            }

            void recordKeeper(const std::string& step)
            {
                const auto* keeper = FirstZookeeper();
                save(step, { { "keeper", keeper != nullptr ? ScreenPos(keeper->getLocation()) : json_t(nullptr) } });
            }

            // ---- the walk sequence ----

            Animal* findWalker()
            {
                for (auto* animal : EntityList<Animal>())
                {
                    if (InPen(animal->getLocation()) && !IsJuvenile(*animal) && animal->anim == Zoo::AnimalAnimation::walk)
                        return animal;
                }
                return nullptr;
            }

            void startWalk(uint8_t zoom)
            {
                _walker = EntityId::GetNull();
                _waited = 0;
                _frame = 0;
                _walkFrames = json_t::array();
                _walkView.reset();
                _stillTicks = 0;
                view(zoom, penCentre());
            }

            // Runs every tick. Scrolling eases in over several frames, so it first waits until the view has stood
            // still for kViewStillTicks; then for an adult to start walking; then saves a frame every kWalkEveryTicks
            // with the walker's screen position.
            void captureWalk(const std::string& step)
            {
                _next--; // stay on this step
                if (_walker.IsNull())
                {
                    const auto viewPos = MainViewPos();
                    _stillTicks = viewPos == _walkView ? _stillTicks + 1 : 0;
                    _walkView = viewPos;
                    if (_stillTicks < kViewStillTicks)
                        return;
                    if (auto* walker = findWalker(); walker != nullptr)
                    {
                        _walker = walker->id;
                        _waited = 0;
                    }
                    else if (++_waited > kMaxWalkerWaitTicks)
                    {
                        violation(step, "no adult walked within " + std::to_string(kMaxWalkerWaitTicks) + " ticks");
                        _next++;
                    }
                    return;
                }
                if (_waited++ % kWalkEveryTicks != 0)
                    return;
                const auto* walker = _walker.IsNull() ? nullptr : getGameState().entities.getEntity<Animal>(_walker);
                if (walker == nullptr)
                {
                    violation(step, "the walker is gone");
                    _next++;
                    return;
                }
                // The crops cut every frame from one screen window, so the view must not move under the walker.
                if (MainViewPos() != _walkView)
                    violation(step, "the view moved during frame " + std::to_string(_frame));
                const auto name = "m10-" + step + "-f" + std::to_string(_frame) + ".png";
                std::error_code ec;
                std::filesystem::create_directories(_outDir / "walk", ec);
                SaveScreenshot(_outDir / "walk", name);
                _walkFrames.push_back({ { "frame", name },
                                        { "species", SpeciesName(*walker) },
                                        { "walking", walker->anim == Zoo::AnimalAnimation::walk },
                                        { "spriteFrame", walker->frame },
                                        { "at", ScreenPos(walker->getLocation()) } });
                if (++_frame == kWalkFrames)
                {
                    _walk.push_back({ { "step", step }, { "frames", _walkFrames } });
                    _next++;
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

    std::unique_ptr<ITour> CreateM10Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M10Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
