/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M21b water-exhibit capture (D-3121): start the game on the m10 base park (m1-control, see BUILD.md) with
 * ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=m21b. It
 *  - removes every guest and closes the park, then builds two glass-fronted water exhibits on the clear plot east of the
 *    pen, each with a pool two land steps deep: three otters (one a pup) in the west one, a colony of five Humboldt
 *    penguins (one a first-year bird) and two shade rocks in the east one;
 *  - scripts an otter's swim: from the land on the pool's west side across the pool to the east side and back, and a
 *    penguin's swim across its pool, and (D-3654) a polar bear's across a 3x3 pool of its own east of the capybara pen, a hippo's and a Nile crocodile's across
 *    pools north of those two pens. Every game tick it records the swimmer's position, z, the ground and water height
 *    under it, its animation and frame and whether it is drawn (`trace`), and checks, absolutely: z is the water
 *    surface on deep tiles and the ground elsewhere, the swim animation shows exactly where a tile is flooded, the
 *    step per tick stays within the species' fastest gait, z never jumps, and it is drawn every tick. While the
 *    swimmer is in the pool it saves a frame every second tick at zoom 0 (`otter-swim/`, `penguin-swim/`);
 *  - halfway across each pool it pauses and saves the exhibit in all four camera rotations (`<who>-r<N>.png`);
 *  - D-3610: a third pen north of the otters, an ordinary steel-fenced one (a capybara refuses a water
 *    exhibit), holds three capybaras (one a pup) round a pond; the capybara's frames
 *    start a tile before the water and end a tile after it (every twelfth tick, from its home tile), so the sequence shows it walk in,
 *    swim across and climb out (`capybara-swim/`).
 * It writes m21b.json and exits 2 on any violation.
 */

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
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/drawing/SpriteAudit.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/entity/Peep.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/welfare/Habitat.h>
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
        constexpr int8_t kZoom = 0;
        constexpr uint8_t kRotations = 4;
        constexpr uint32_t kMaxLegTicks = 3000;
        constexpr std::string_view kSteel = "zoo.wall.fence_steel";
        constexpr std::string_view kGlass = "zoo.wall.glass";
        constexpr std::string_view kShadeRock = "zoo.scenery_small.shade_rock";
        constexpr std::string_view kOtter = "zoo.animal.otter";
        constexpr std::string_view kPenguin = "zoo.animal.humboldt_penguin";
        constexpr std::string_view kCapybara = "zoo.animal.capybara";
        constexpr std::string_view kPolarBear = "zoo.animal.polar_bear";
        constexpr std::string_view kHippo = "zoo.animal.hippo";
        constexpr std::string_view kCrocodile = "zoo.animal.nile_crocodile";
        // The glass faces +y, the side the camera looks at in rotation 0; the path runs along it.
        constexpr Direction kGlassSide = 1;
        constexpr uint16_t kJuvenileAgeDays = 10;

        struct Exhibit
        {
            const char* who;
            std::string_view species;
            TileCoordsXY min, max;           // the fenced rectangle
            TileCoordsXY poolMin, poolMax;   // two land steps deep
            std::vector<TileCoordsXY> homes; // where the animals are placed, the swimmer first
            std::vector<TileCoordsXY> rocks;
            TileCoordsXY swimTo; // the land tile across the pool the swimmer heads for (and back to its home)
            int32_t edge{};      // frames are saved this many tiles out from the pool too (the walk in and the climb out)
            uint32_t frameEvery{ 2 }; // a frame every this many game ticks
            uint32_t maxFrames{ 48 };
            bool glass{ true }; // a glass-fronted water exhibit; false is an ordinary steel-fenced pen with a pond
        };

        // The m1 parks own every tile but the spawn's; their path loop and pen fill x 10..16, y 13..19 (as m14).
        const std::array<Exhibit, 6> kExhibits = { {
            { "otter", kOtter, { 18, 19 }, { 23, 23 }, { 19, 20 }, { 22, 22 }, { { 18, 21 }, { 18, 20 }, { 23, 22 } }, {},
              { 23, 21 } },
            { "penguin", kPenguin, { 25, 19 }, { 29, 23 }, { 26, 20 }, { 28, 22 },
              { { 25, 21 }, { 25, 22 }, { 29, 22 }, { 29, 23 }, { 28, 23 } }, { { 25, 19 }, { 29, 19 } }, { 29, 21 } },
            { "capybara", kCapybara, { 18, 12 }, { 23, 16 }, { 19, 13 }, { 22, 15 }, { { 18, 14 }, { 18, 13 }, { 23, 15 } },
              {}, { 23, 14 }, 1, 12, 64, false },
            // D-3654: a pair of polar bears in a 3x3 pool, east of the capybara pen, behind glass.
            { "polar-bear", kPolarBear, { 25, 12 }, { 30, 16 }, { 27, 13 }, { 29, 15 }, { { 25, 14 }, { 26, 14 } }, {},
              { 30, 14 }, 1, 8, 96 },
            // I-pair 3 (D-3654): a pair of hippos in a 5x5 pool (49% land, inside the species' 25 to 50% band) and a pair of Nile crocodiles in a 3x4 pool, north of the
            // capybara and polar-bear pens, behind glass.
            { "hippo", kHippo, { 18, 3 }, { 24, 9 }, { 19, 4 }, { 23, 8 }, { { 18, 6 }, { 18, 7 } }, {}, { 24, 6 }, 1, 8, 96 },
            { "crocodile", kCrocodile, { 26, 3 }, { 30, 8 }, { 27, 4 }, { 29, 7 }, { { 26, 5 }, { 26, 6 } }, {}, { 30, 5 }, 1,
              8, 96 },
        } };
        constexpr TileCoordsXY kPathFrom{ 18, 24 };
        constexpr TileCoordsXY kPathTo{ 29, 24 };

        // The pools' depth in land steps: two by default (deep), `ZOO_M21B_POOL_STEPS=1` digs ponds (D-3591).
        uint8_t PoolSteps()
        {
            const char* steps = std::getenv("ZOO_M21B_POOL_STEPS");
            const auto value = steps != nullptr ? std::strtol(steps, nullptr, 10) : 2;
            return static_cast<uint8_t>(std::clamp<long>(value, 1, 4));
        }

        void SetPaused(bool paused)
        {
            if (paused)
                gGamePaused |= GAME_PAUSED_NORMAL;
            else
                gGamePaused &= static_cast<uint8_t>(~GAME_PAUSED_NORMAL);
        }

        Zoo::Animal* GetAnimal(EntityId id)
        {
            return id.IsNull() ? nullptr : getGameState().entities.getEntity<Zoo::Animal>(id);
        }

        bool InPool(const Exhibit& e, const TileCoordsXY& t)
        {
            return t.x >= e.poolMin.x && t.x <= e.poolMax.x && t.y >= e.poolMin.y && t.y <= e.poolMax.y;
        }

        class M21bTour final : public ITour
        {
        public:
            explicit M21bTour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                std::error_code ec;
                _swimmer.fill(EntityId::GetNull());
                for (const auto& e : kExhibits)
                    std::filesystem::create_directories(_outDir / (std::string(e.who) + "-swim"), ec);
                _steps = { [this] { settle(); }, [this] { clearGuests(); }, [this] { build(); } };
                for (size_t i = 0; i < kExhibits.size(); i++)
                {
                    _steps.push_back([this, i] { view(i, 0); }); // the swim frames are of this exhibit
                    // A swimmer roams while the earlier exhibits run (a capybara into its pond): home first, no frames.
                    _steps.push_back([this, i] { startLeg(i, kExhibits[i].homes.front(), false); });
                    _steps.push_back([this, i] { traceUntil(i, false); });
                    _steps.push_back([this, i] { startLeg(i, kExhibits[i].swimTo); });
                    _steps.push_back([this, i] { traceUntil(i, true); }); // to the middle of the pool
                    for (uint8_t rotation = 0; rotation < kRotations; rotation++)
                    {
                        _steps.push_back([this, i, rotation] { view(i, rotation); });
                        _steps.push_back([this, i, rotation] { still(i, rotation); });
                    }
                    _steps.push_back([this, i] { view(i, 0); });
                    _steps.push_back([this, i] { traceUntil(i, false); }); // across and out
                    _steps.push_back([this, i] { startLeg(i, kExhibits[i].homes.front()); });
                    _steps.push_back([this, i] { traceUntil(i, false); }); // and back
                }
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
                        _active = nullptr;
                    return;
                }
                if (_next < _steps.size())
                    _steps[_next++]();
            }

        private:
            std::filesystem::path _outDir;
            std::vector<std::function<void()>> _steps;
            std::function<bool()> _active;
            size_t _next{};
            uint32_t _wait{ 60 };
            std::vector<std::string> _violations;
            std::vector<std::string> _staged;
            json_t _trace = json_t::array();
            json_t _stills = json_t::array();
            std::array<EntityId, kExhibits.size()> _swimmer{};
            std::array<uint32_t, kExhibits.size()> _frames{};
            std::array<uint32_t, kExhibits.size()> _swimTicks{};
            bool _framesOn{ true }; // the current leg saves swim frames
            TileCoordsXY _legTarget{};
            std::optional<json_t> _last;
            uint32_t _legTicks{};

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

            void clearGuests()
            {
                std::vector<Guest*> guests;
                for (auto* guest : EntityList<Guest>())
                    guests.push_back(guest);
                for (auto* guest : guests)
                    PeepEntityRemove(guest);
                getGameState().park.flags.unset(ParkFlag::parkOpen);
                stage("removed " + std::to_string(guests.size()) + " guests and closed the park");
                settle();
            }

            // The exhibits as a player would build them, with no money and research ignored for the species.
            void build()
            {
                auto& gameState = getGameState();
                const bool hadNoMoney = gameState.park.flags.has(ParkFlag::noMoney);
                const bool hadIgnoreResearch = gameState.cheats.ignoreResearchStatus;
                gameState.park.flags.set(ParkFlag::noMoney);
                gameState.cheats.ignoreResearchStatus = true;
                Zoo::ScriptedParkBuilder builder(gameState, *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                builder.pathLine(kPathFrom, kPathTo);
                for (const auto& e : kExhibits)
                {
                    for (int32_t y = e.poolMin.y; y <= e.poolMax.y; y++)
                        for (int32_t x = e.poolMin.x; x <= e.poolMax.x; x++)
                            builder.pool({ x, y }, PoolSteps());
                    if (e.glass)
                        builder.exhibitRect(e.min, e.max, kSteel, kGlass, kGlassSide);
                    else
                        builder.fenceRect(e.min, e.max, kSteel);
                    for (const auto& rock : e.rocks)
                        builder.scenery(rock, kShadeRock);
                    for (const auto& home : e.homes)
                        builder.animal(home, e.species);
                }
                const auto result = builder.finish();
                gameState.park.flags.set(ParkFlag::noMoney, hadNoMoney);
                gameState.cheats.ignoreResearchStatus = hadIgnoreResearch;
                if (!result.success)
                {
                    violation("build", result.error);
                    finish();
                    return;
                }
                for (size_t i = 0; i < kExhibits.size(); i++)
                    pickAnimals(i);
                stage("five glass-fronted water exhibits, 3 otters (one a pup), 5 penguins (one first-year), 2 polar bears, 2 hippos "
                      "and 2 Nile crocodiles (one a juvenile each), and a pond pen with 3 capybaras (one a pup)");
                settle();
            }

            // The swimmer is the animal on the exhibit's first home; the last one placed becomes a juvenile.
            void pickAnimals(size_t i)
            {
                const auto& e = kExhibits[i];
                const auto species = GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(e.species);
                std::vector<Zoo::Animal*> found;
                for (auto* animal : EntityList<Zoo::Animal>())
                    if (animal->speciesIndex == species)
                        found.push_back(animal);
                if (found.size() != e.homes.size())
                {
                    violation("build", std::string(e.who) + ": " + std::to_string(found.size()) + " animals placed");
                    return;
                }
                const TileCoordsXY first = e.homes.front();
                for (auto* animal : found)
                {
                    if (TileCoordsXY{ CoordsXY{ animal->x, animal->y } } == first)
                        _swimmer[i] = animal->id;
                }
                auto* young = found.back()->id == _swimmer[i] ? found.front() : found.back();
                young->ageDays = kJuvenileAgeDays;
                if (young->lifespanDays == 0)
                    young->lifespanDays = 700;
                if (_swimmer[i].IsNull())
                    violation("build", std::string(e.who) + ": no animal on the swimmer's tile");
            }

            void startLeg(size_t i, const TileCoordsXY& to, bool frames = true)
            {
                _framesOn = frames;
                auto* a = GetAnimal(_swimmer[i]);
                if (a == nullptr)
                    return;
                a->state = Zoo::AnimalState::roaming;
                a->subState = 0;
                a->stateTimer = 0;
                a->destination = to.toCoordsXY().toTileCentre();
                _legTarget = to;
                // The pose a roam starts in (the sim's own roam sets walk); settleLocomotion turns it to swim in the deep.
                a->anim = Zoo::AnimalAnimation::walk;
                a->frame = 0;
                a->frameTimer = 0;
                a->strideProgress = 0;
                _legTicks = 0;
                stage(std::string(kExhibits[i].who) + " heads for (" + std::to_string(to.x) + "," + std::to_string(to.y) + ")");
                SetPaused(false);
            }

            // Records the swimmer every game tick. With `toMiddle`, stops (and pauses) once it reaches the middle of the
            // pool (the middle column); otherwise once it has stopped roaming.
            void traceUntil(size_t i, bool toMiddle)
            {
                SetPaused(false);
                _active = [this, i, toMiddle] {
                    auto* a = GetAnimal(_swimmer[i]);
                    if (a == nullptr)
                    {
                        violation("trace", std::string(kExhibits[i].who) + " is gone");
                        return true;
                    }
                    a->fullness = Zoo::Animal::kMaxNeed;
                    a->thirst = Zoo::Animal::kMaxNeed;
                    sample(i, *a);
                    if (++_legTicks > kMaxLegTicks)
                    {
                        violation("trace", std::string(kExhibits[i].who) + " did not finish its leg");
                        return true;
                    }
                    const TileCoordsXY tile{ CoordsXY{ a->x, a->y } };
                    const auto middle = (kExhibits[i].poolMin.x + kExhibits[i].poolMax.x + 1) / 2;
                    if (toMiddle && InPool(kExhibits[i], tile) && tile.x == middle)
                    {
                        SetPaused(true);
                        stage(std::string(kExhibits[i].who) + " paused mid-pool for the rotation stills");
                        return true;
                    }
                    if (toMiddle || a->state == Zoo::AnimalState::roaming)
                        return false;
                    // The leg must end where it was sent: a swimmer that stops short or turns back fails.
                    if (tile != _legTarget)
                        violation("trace", std::string(kExhibits[i].who) + " stopped at (" + std::to_string(tile.x) + ","
                            + std::to_string(tile.y) + "), not (" + std::to_string(_legTarget.x) + "," + std::to_string(_legTarget.y) + ")");
                    return true;
                };
            }

            void sample(size_t i, const Zoo::Animal& a)
            {
                const auto tick = getGameState().currentTicks;
                if (_last.has_value() && (*_last)["gameTick"].get<uint32_t>() == tick)
                    return; // no game tick since the last sample (paused, or a fast frame)
                const auto& e = kExhibits[i];
                const CoordsXY at{ a.x, a.y };
                const int32_t ground = TileElementHeight(at);
                const int32_t water = TileElementWaterHeight(at);
                const bool flooded = water > ground; // a swimmer swims on any flooded tile, a pond as much as a pool (D-3591)
                const bool drawn = a.x != kLocationNull && a.spriteData.spriteRect.getWidth() > 0;
                const bool swims = a.anim == Zoo::AnimalAnimation::swim;
                json_t file = nullptr;
                const TileCoordsXY tile{ at };
                const bool nearPool = tile.x >= e.poolMin.x - e.edge && tile.x <= e.poolMax.x + e.edge
                    && tile.y >= e.poolMin.y - e.edge && tile.y <= e.poolMax.y + e.edge;
                if (_framesOn && nearPool && _swimTicks[i]++ % e.frameEvery == 0 && _frames[i] < e.maxFrames)
                {
                    char name[48];
                    std::snprintf(name, sizeof(name), "%s-swim/%s-swim-%02u.png", e.who, e.who, _frames[i]++);
                    SaveScreenshot(_outDir, name);
                    file = name;
                }
                json_t s = { { "who", e.who },    { "gameTick", tick }, { "x", a.x },        { "y", a.y },
                             { "z", a.z },        { "ground", ground }, { "water", water },  { "flooded", flooded },
                             { "swim", swims },   { "frame", a.frame }, { "visible", drawn }, { "file", file },
                             { "anim", static_cast<int>(a.anim) }, { "state", static_cast<int>(a.state) } };
                if (const auto screen = WorldToScreen({ a.x, a.y, a.z }))
                    s["screen"] = { screen->x, screen->y };
                check(i, a, s);
                _trace.push_back(s);
                _last = s;
            }

            // The absolute and continuity checks on one sample against the one before.
            void check(size_t i, const Zoo::Animal& a, const json_t& s)
            {
                const std::string where = std::string(kExhibits[i].who) + " tick " + std::to_string(s["gameTick"].get<uint32_t>());
                const auto ground = s["ground"].get<int32_t>();
                const auto water = s["water"].get<int32_t>();
                if (!s["visible"].get<bool>())
                    violation(where, "not drawn");
                if (a.z != std::max(ground, water))
                    violation(where, "z " + std::to_string(a.z) + " is not the surface it stands on ("
                        + std::to_string(std::max(ground, water)) + ")");
                if (s["swim"].get<bool>() != s["flooded"].get<bool>())
                    violation(where, s["flooded"].get<bool>() ? "stands on water" : "swims out of the water");
                if (!_last.has_value() || (*_last)["who"] != s["who"])
                    return;
                const auto dt = s["gameTick"].get<uint32_t>() - (*_last)["gameTick"].get<uint32_t>();
                const auto* species = GetContext()->GetObjectManager().GetLoadedObject<Zoo::AnimalObject>(a.speciesIndex);
                const int32_t maxStep = species != nullptr ? 2 * species->getSpecies().gaits.maxStepPerTick() : 8;
                const auto step = std::abs(a.x - (*_last)["x"].get<int32_t>()) + std::abs(a.y - (*_last)["y"].get<int32_t>());
                if (step > maxStep * static_cast<int32_t>(dt))
                    violation(where, "moved " + std::to_string(step) + " units in " + std::to_string(dt) + " ticks");
                if (a.z != (*_last)["z"].get<int32_t>())
                    violation(where, "z jumped from " + std::to_string((*_last)["z"].get<int32_t>()) + " to " + std::to_string(a.z));
                // Only a walk or swim pose may change position: anything else slides.
                if (step > 0 && a.anim != Zoo::AnimalAnimation::walk && a.anim != Zoo::AnimalAnimation::swim)
                    violation(where, "moved " + std::to_string(step) + " units in a standing pose");
            }

            void view(size_t i, uint8_t rotation)
            {
                const auto& e = kExhibits[i];
                const TileCoordsXY centre{ (e.min.x + e.max.x + 1) / 2, (e.min.y + e.max.y + 1) / 2 };
                if (auto* main = WindowGetMain(); main != nullptr && main->viewport != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ kZoom }, false);
                    for (uint8_t turns = 0; turns < kRotations && main->viewport->rotation != rotation; turns++)
                        ViewportRotateSingle(main, 1);
                    if (main->viewport->rotation != rotation)
                        violation("view", "could not turn the camera to rotation " + std::to_string(rotation));
                    const auto at = centre.toCoordsXY();
                    WindowScrollToLocation(*main, { at, TileElementHeight(at) });
                }
                settle(kViewSettleTicks);
            }

            void still(size_t i, uint8_t rotation)
            {
                const auto file = std::string(kExhibits[i].who) + "-r" + std::to_string(rotation) + ".png";
                SaveScreenshot(_outDir, file);
                json_t still = { { "who", kExhibits[i].who }, { "rotation", rotation }, { "file", file } };
                if (auto* a = GetAnimal(_swimmer[i]))
                {
                    if (const auto screen = WorldToScreen({ a->x, a->y, a->z }))
                        still["screen"] = { screen->x, screen->y };
                    still["swim"] = a->anim == Zoo::AnimalAnimation::swim;
                }
                _stills.push_back(std::move(still));
                settle(2);
            }

            void finish()
            {
                for (size_t i = 0; i < kExhibits.size(); i++)
                {
                    if (_frames[i] == 0)
                        violation("trace", std::string(kExhibits[i].who) + " was never captured in the pool");
                }
                const json_t out = {
                    { "trace", _trace }, { "stills", _stills }, { "staged", _staged }, { "violations", _violations }
                };
                std::ofstream(_outDir / "m21b.json") << out.dump(1) << '\n';
                Log("wrote m21b.json (" + std::to_string(_trace.size()) + " samples, " + std::to_string(_violations.size())
                    + " violations)");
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

    std::unique_ptr<ITour> CreateM21bTour(std::filesystem::path outDir)
    {
        return std::make_unique<M21bTour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
