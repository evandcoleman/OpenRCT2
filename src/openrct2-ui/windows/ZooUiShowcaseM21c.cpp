/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M21c walk-through aviary capture: start the game on the m10 base park (m1-control, see BUILD.md) with
 * ZOO_UI_SHOWCASE=<dir> and ZOO_UI_SHOWCASE_TOUR=m21c. It
 *  - removes every guest and closes the park, then builds an all-net aviary with a net door at each end, a footpath
 *    running through it from door to door, two perches, two branches and a water trough, and houses two scarlet macaws
 *    (one a juvenile) and two kookaburras (one a juvenile);
 *  - saves the aviary in all four camera rotations (`aviary-r<N>.png`) and once at zoom 1 (`aviary-z1.png`);
 *  - scripts three legs, not ambient behaviour: (a) a macaw flies from a branch to the post and back (`macaw-fly/`),
 *    (b) a guest walks the path in at one door and out at the other (`guest-walk/`), (c) a net panel is taken away and
 *    a kookaburra, unhoused by the sim, walks out through the gap (`escape/`). Frames are every second game tick at
 *    zoom 0.
 * Every game tick of every scripted actor is recorded (position, z, tile, drawn, animation, frame, state, and for the
 * flier its ground shadow) into m21c.json, and checked absolutely: a flier's z is the flight plan's and never above
 * the ceiling, a landed bird stands exactly on the ground or on the perch's top, the fly animation shows exactly while
 * flying, the shadow is under a flier in the air and nowhere else, a walker stands on the ground, everyone is drawn
 * every tick, and a leg ends on the tile it was sent to; and for continuity (bounded step, bounded climb, no move in a
 * standing pose). It exits 2 on any violation.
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
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/FlightPath.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/paint/Paint.Animal.h>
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
        constexpr uint32_t kFrameEveryTicks = 2;
        constexpr uint32_t kMaxLegTicks = 4000;
        constexpr uint32_t kPerchedHoldTicks = 24; // samples taken on the perch after a landing
        constexpr uint32_t kGapCheckTick = 3;       // tour ticks after the panel goes, enough for a game tick to have run
        constexpr uint16_t kHoldTimer = 60000;     // a scripted bird stays put until the script moves it
        constexpr uint16_t kJuvenileAgeDays = 10;
        // The most a guest moves in one game tick, in world units (|dx| + |dy|): a walking peep covers a few.
        constexpr int32_t kMaxGuestStep = 6;
        constexpr int32_t kMaxGuestZStep = 2;
        constexpr std::string_view kNet = "zoo.wall.net";
        constexpr std::string_view kNetDoor = "zoo.wall.net_door";
        constexpr std::string_view kBranch = "zoo.scenery_small.perch_branch";
        constexpr std::string_view kPost = "zoo.scenery_small.perch_post";
        constexpr std::string_view kTrough = "zoo.scenery_small.water_trough";
        constexpr std::string_view kMacaw = "zoo.animal.scarlet_macaw";
        constexpr std::string_view kKookaburra = "zoo.animal.kookaburra";

        // The m1 parks own every tile but the spawn's; their path loop and pen fill x 10..16, y 13..19 (as m14, m21b).
        // The aviary runs east-west with a footpath along y = 22 through a net door at each end (edges: 0 is -x, 1 is +y,
        // 2 is +x, 3 is -y).
        constexpr TileCoordsXY kMin{ 19, 20 };
        constexpr TileCoordsXY kMax{ 26, 24 };
        constexpr int32_t kPathY = 22;
        constexpr TileCoordsXY kPathFrom{ 18, kPathY }; // outside the west door
        constexpr TileCoordsXY kPathTo{ 27, kPathY };   // outside the east door
        constexpr TileCoordsXY kWestDoor{ kMin.x, kPathY };
        constexpr TileCoordsXY kEastDoor{ kMax.x, kPathY };
        constexpr Direction kWestEdge = 0;
        constexpr Direction kEastEdge = 2;
        constexpr Direction kNorthEdge = 3;
        constexpr TileCoordsXY kBranchA{ 21, 21 };
        constexpr TileCoordsXY kPostA{ 24, 21 };
        constexpr TileCoordsXY kBranchB{ 21, 23 };
        constexpr TileCoordsXY kPostB{ 24, 23 };
        constexpr TileCoordsXY kTroughTile{ 19, 24 };
        // The panel taken away: the north wall over (23, 20); the bird walks out north to (23, 17).
        constexpr TileCoordsXY kGapTile{ 23, kMin.y };
        constexpr TileCoordsXY kBeyondGap{ 23, 17 };
        constexpr TileCoordsXY kViewCentre{ (kMin.x + kMax.x + 1) / 2, (kMin.y + kMax.y + 1) / 2 };

        struct Placement
        {
            std::string_view species;
            TileCoordsXY tile;
            bool juvenile;
        };
        // The scripted macaw first, the escapee second.
        constexpr std::array<Placement, 4> kBirds = { {
            { kMacaw, { 21, 20 }, false },
            { kKookaburra, { 23, 21 }, false },
            { kMacaw, { 25, 23 }, true },
            { kKookaburra, { 25, 20 }, true },
        } };

        enum Actor : size_t
        {
            macaw,
            guest,
            escapee,
            actorCount
        };
        constexpr std::array<const char*, actorCount> kWho = { "macaw", "guest", "escapee" };
        constexpr std::array<const char*, actorCount> kFrameDir = { "macaw-fly", "guest-walk", "escape" };
        constexpr std::array<uint32_t, actorCount> kMaxFrames = { 90, 160, 110 };

        void SetPaused(bool paused)
        {
            if (paused)
                gGamePaused |= GAME_PAUSED_NORMAL;
            else
                gGamePaused &= static_cast<uint8_t>(~GAME_PAUSED_NORMAL);
        }

        TileCoordsXY TileOf(const CoordsXY& at)
        {
            return TileCoordsXY{ at };
        }

        CoordsXY CentreOf(const TileCoordsXY& tile)
        {
            return tile.toCoordsXY().toTileCentre();
        }

        bool InAviary(const TileCoordsXY& t)
        {
            return t.x >= kMin.x && t.x <= kMax.x && t.y >= kMin.y && t.y <= kMax.y;
        }

        std::string TileName(const TileCoordsXY& t)
        {
            return "(" + std::to_string(t.x) + "," + std::to_string(t.y) + ")";
        }

        // What every actor shares each tick, whether it is a bird or a guest.
        struct Pose
        {
            int32_t x, y, z;
            bool drawn;
            int anim;
            int frame;
            int state;
        };

        class M21cTour final : public ITour
        {
        public:
            explicit M21cTour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
                std::error_code ec;
                for (const auto* dir : kFrameDir)
                    std::filesystem::create_directories(_outDir / dir, ec);
                _steps = { [this] { settle(); }, [this] { clearGuests(); }, [this] { build(); } };
                for (uint8_t rotation = 0; rotation < kRotations; rotation++)
                {
                    _steps.push_back([this, rotation] { view(rotation, kZoom); });
                    _steps.push_back([this, rotation] { still("aviary-r" + std::to_string(rotation) + ".png"); });
                }
                _steps.push_back([this] { view(0, 1); });
                _steps.push_back([this] { still("aviary-z1.png"); });
                _steps.push_back([this] { view(0, kZoom); });
                // (a) a macaw flies from the branch to the post and back, perched exactly on each top.
                _steps.push_back([this] { perchMacaw(kBranchA); });
                _steps.push_back([this] { flyMacaw(kPostA); });
                _steps.push_back([this] { traceFlight(); });
                _steps.push_back([this] { flyMacaw(kBranchA); });
                _steps.push_back([this] { traceFlight(); });
                // (b) a guest walks in at the west door and out at the east one.
                _steps.push_back([this] { spawnGuest(); });
                _steps.push_back([this] { traceGuest(); });
                // (c) a net panel is taken away; the sim unhouses the kookaburra and it walks out through the gap.
                _steps.push_back([this] { openGap(); });
                _steps.push_back([this] { traceEscape(); });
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
            std::array<EntityId, 4> _birds{ EntityId::GetNull(), EntityId::GetNull(), EntityId::GetNull(),
                                            EntityId::GetNull() };
            EntityId _guest = EntityId::GetNull();
            std::array<uint32_t, actorCount> _frames{};
            std::array<uint32_t, actorCount> _ticks{};
            std::array<std::vector<TileCoordsXY>, actorCount> _visited;
            std::optional<json_t> _last;
            uint32_t _legTicks{};
            uint32_t _holdTicks{};
            TileCoordsXY _legTarget{};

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

            Zoo::Animal* bird(size_t i)
            {
                return _birds[i].IsNull() ? nullptr : getGameState().entities.getEntity<Zoo::Animal>(_birds[i]);
            }

            Guest* walker()
            {
                return _guest.IsNull() ? nullptr : getGameState().entities.getEntity<Guest>(_guest);
            }

            // The two scripted birds: the first macaw and the first kookaburra.
            Zoo::Animal* birdOf(Actor actor)
            {
                return bird(actor == macaw ? 0 : 1);
            }

            void clearGuests()
            {
                std::vector<Guest*> guests;
                for (auto* g : EntityList<Guest>())
                    guests.push_back(g);
                for (auto* g : guests)
                    PeepEntityRemove(g);
                getGameState().park.flags.unset(ParkFlag::parkOpen);
                stage("removed " + std::to_string(guests.size()) + " guests and closed the park");
                settle();
            }

            // The aviary as a player would build it, with no money and research ignored for the two species.
            void build()
            {
                auto& gameState = getGameState();
                const bool hadNoMoney = gameState.park.flags.has(ParkFlag::noMoney);
                const bool hadIgnoreResearch = gameState.cheats.ignoreResearchStatus;
                gameState.park.flags.set(ParkFlag::noMoney);
                gameState.cheats.ignoreResearchStatus = true;
                Zoo::ScriptedParkBuilder builder(gameState, *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                // The path goes in last: a wall cannot be built across a footpath, and the doors are walls on its tiles' edges.
                builder.fenceRect(kMin, kMax, kNet);
                builder.removeFence(kWestDoor, kWestEdge).fence(kWestDoor, kWestEdge, kNetDoor);
                builder.removeFence(kEastDoor, kEastEdge).fence(kEastDoor, kEastEdge, kNetDoor);
                builder.pathLine(kPathFrom, kPathTo);
                builder.scenery(kBranchA, kBranch).scenery(kPostA, kPost).scenery(kBranchB, kBranch).scenery(kPostB, kPost);
                builder.scenery(kTroughTile, kTrough);
                for (const auto& b : kBirds)
                    builder.animal(b.tile, b.species);
                const auto result = builder.finish();
                gameState.park.flags.set(ParkFlag::noMoney, hadNoMoney);
                gameState.cheats.ignoreResearchStatus = hadIgnoreResearch;
                if (!result.success)
                {
                    violation("build", result.error);
                    finish();
                    return;
                }
                pickBirds();
                stage("a net aviary with a door at each end, a footpath through it, two perches, two branches and a trough: "
                      "2 scarlet macaws (one juvenile) and 2 kookaburras (one juvenile)");
                settle();
            }

            // Each bird is the animal on its placement tile; the juveniles are aged back.
            void pickBirds()
            {
                for (size_t i = 0; i < kBirds.size(); i++)
                {
                    const auto species = GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(kBirds[i].species);
                    for (auto* animal : EntityList<Zoo::Animal>())
                    {
                        if (animal->speciesIndex != species || TileOf({ animal->x, animal->y }) != kBirds[i].tile)
                            continue;
                        _birds[i] = animal->id;
                        if (kBirds[i].juvenile)
                        {
                            animal->ageDays = kJuvenileAgeDays;
                            if (animal->lifespanDays == 0)
                                animal->lifespanDays = 700;
                        }
                    }
                    if (_birds[i].IsNull())
                        violation("build", std::string(kBirds[i].species) + " not found on " + TileName(kBirds[i].tile));
                }
            }

            int32_t perchTop(const Zoo::Animal& a, const TileCoordsXY& tile)
            {
                const auto* habitat = Zoo::GetZooState(getGameState()).findHabitat(a.enclosure);
                if (habitat != nullptr)
                    for (const auto& perch : habitat->perches)
                        if (perch.tile == tile)
                            return perch.z;
                return -1;
            }

            // The macaw on a perch's top, holding still: the start of a scripted leg.
            void perchMacaw(const TileCoordsXY& perch)
            {
                auto* a = birdOf(macaw);
                if (a == nullptr)
                    return;
                const auto top = perchTop(*a, perch);
                if (top < 0)
                {
                    violation("perch", "no perch found on " + TileName(perch) + " (is the aviary an aviary?)");
                    return;
                }
                holdBird(*a, { CentreOf(perch), top });
                stage("macaw on the perch at " + TileName(perch));
                settle(4);
            }

            void holdBird(Zoo::Animal& a, const CoordsXYZ& at)
            {
                a.moveTo(at);
                a.state = Zoo::AnimalState::idle;
                a.subState = 0;
                a.stateTimer = kHoldTimer;
                a.anim = Zoo::AnimalAnimation::idle;
                a.frame = 0;
                a.frameTimer = 0;
                a.fullness = Zoo::Animal::kMaxNeed;
                a.thirst = Zoo::Animal::kMaxNeed;
                a.clearFlight();
            }

            // The flight a roam starts (Animal::beginFlight is the sim's own; this builds the same segment for a scripted
            // target from the species' fly gait and the aviary's ceiling).
            void flyMacaw(const TileCoordsXY& perch)
            {
                auto* a = birdOf(macaw);
                if (a == nullptr)
                    return;
                const auto* species = GetContext()->GetObjectManager().GetLoadedObject<Zoo::AnimalObject>(a->speciesIndex);
                const auto top = perchTop(*a, perch);
                if (species == nullptr || top < 0)
                {
                    violation("fly", "no species or no perch on " + TileName(perch));
                    return;
                }
                const CoordsXYZ target{ CentreOf(perch), top };
                const auto ceiling = std::max(TileElementHeight({ a->x, a->y }), TileElementHeight(target))
                    + Zoo::kAviaryCeilingRise;
                const auto plan = Zoo::PlanFlight(a->getLocation(), target, species->getSpecies().gaits.fly, ceiling);
                a->flightFrom = plan.from;
                a->flightTo = plan.to;
                a->flightCeiling = plan.ceiling;
                a->flightSteps = static_cast<uint16_t>(plan.steps);
                a->flightArc = static_cast<int16_t>(plan.arc);
                a->flightStep = 0;
                a->flightPurpose = Zoo::AnimalState::roaming;
                a->destination = { target.x, target.y };
                a->routeFrom = { -1, -1 };
                a->moveRemainder = 0;
                a->state = Zoo::AnimalState::flying;
                a->subState = 0;
                a->anim = Zoo::AnimalAnimation::fly;
                a->frame = 0;
                a->frameTimer = 0;
                _legTarget = perch;
                _legTicks = 0;
                _holdTicks = 0;
                _last.reset();
                stage("macaw flies to the perch at " + TileName(perch) + " in " + std::to_string(plan.steps) + " ticks");
                SetPaused(false);
            }

            // Records the macaw every game tick until it has landed and held still on the perch for a while.
            void traceFlight()
            {
                SetPaused(false);
                _active = [this] {
                    auto* a = birdOf(macaw);
                    if (a == nullptr)
                    {
                        violation("trace", "the macaw is gone");
                        return true;
                    }
                    keepFed(*a);
                    sample(macaw, *a);
                    if (++_legTicks > kMaxLegTicks)
                    {
                        violation("trace", "the macaw did not land");
                        return true;
                    }
                    if (a->state == Zoo::AnimalState::flying)
                        return false;
                    if (_holdTicks++ == 0)
                        a->stateTimer = kHoldTimer; // keep it where it landed for the hold samples
                    if (_holdTicks < kPerchedHoldTicks)
                        return false;
                    if (TileOf({ a->x, a->y }) != _legTarget)
                        violation("trace", "the macaw landed on " + TileName(TileOf({ a->x, a->y })) + ", not "
                            + TileName(_legTarget));
                    return true;
                };
            }

            static void keepFed(Zoo::Animal& a)
            {
                a.fullness = Zoo::Animal::kMaxNeed;
                a.thirst = Zoo::Animal::kMaxNeed;
            }

            // A guest at the west end of the path, outside the aviary; it walks the straight path east.
            void spawnGuest()
            {
                const CoordsXY at = CentreOf(kPathFrom);
                auto* g = Guest::generate({ at, TileElementHeight(at) });
                if (g == nullptr)
                {
                    violation("guest", "no room for a guest");
                    return;
                }
                g->outsideOfPark = false;
                g->cashInPocket = 10000;
                g->hunger = 0;
                g->thirst = 0;
                g->resetPathfindGoal();
                _guest = g->id;
                _legTarget = kPathTo;
                _legTicks = 0;
                _last.reset();
                _visited[guest].clear();
                stage("a guest at " + TileName(kPathFrom) + " heads east along the path through the aviary");
                SetPaused(false);
            }

            void traceGuest()
            {
                SetPaused(false);
                _active = [this] {
                    auto* g = walker();
                    if (g == nullptr)
                    {
                        violation("trace", "the guest is gone");
                        return true;
                    }
                    // It starts falling onto the path; the trace begins once it walks.
                    if (!_last.has_value() && g->state != PeepState::walking)
                    {
                        if (++_legTicks > kMaxLegTicks)
                        {
                            violation("trace", "the guest never started walking");
                            return true;
                        }
                        return false;
                    }
                    sampleGuest(*g);
                    if (++_legTicks > kMaxLegTicks)
                    {
                        violation("trace", "the guest did not cross the aviary");
                        return true;
                    }
                    const auto tile = TileOf({ g->x, g->y });
                    if (tile != _legTarget)
                        return false;
                    checkPassedDoors();
                    return true;
                };
            }

            void checkPassedDoors()
            {
                const auto& seen = _visited[guest];
                const auto west = std::find(seen.begin(), seen.end(), kWestDoor);
                const auto east = std::find(seen.begin(), seen.end(), kEastDoor);
                if (west == seen.end() || east == seen.end() || west > east)
                    violation("guest", "it did not pass the west door and then the east door");
            }

            // The panel over the gap tile goes: the action runs at once, so the sim has unhoused the kookaburra standing just
            // inside it (D-3110) before any game tick has run, and the script sends it out through the gap, where the sim's
            // own escapee would wander at random.
            void openGap()
            {
                auto* a = birdOf(escapee);
                if (a == nullptr)
                    return;
                holdBird(*a, { CentreOf({ kGapTile.x, kGapTile.y + 1 }), TileElementHeight(CentreOf(kGapTile)) });
                auto& gameState = getGameState();
                const bool hadNoMoney = gameState.park.flags.has(ParkFlag::noMoney);
                gameState.park.flags.set(ParkFlag::noMoney);
                Zoo::ScriptedParkBuilder builder(gameState, *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                const auto result = builder.removeFence(kGapTile, kNorthEdge).finish();
                gameState.park.flags.set(ParkFlag::noMoney, hadNoMoney);
                if (!result.success)
                {
                    violation("gap", result.error);
                    finish();
                    return;
                }
                // Loose, as the sim leaves it, and sent through the gap.
                a->state = Zoo::AnimalState::unhoused;
                a->subState = 1;
                a->stateTimer = 0;
                a->routeFrom = { -1, -1 };
                a->destination = CentreOf(kBeyondGap);
                a->anim = Zoo::AnimalAnimation::walk;
                _legTarget = kBeyondGap;
                _legTicks = 0;
                _last.reset();
                _visited[escapee].clear();
                stage("the net panel over " + TileName(kGapTile) + " is taken away: the kookaburra is loose and walks out");
                SetPaused(false);
            }

            void traceEscape()
            {
                SetPaused(false);
                _active = [this] {
                    auto* a = birdOf(escapee);
                    if (a == nullptr)
                    {
                        violation("trace", "the escapee is gone");
                        return true;
                    }
                    sample(escapee, *a);
                    // The zoo recomputes enclosures at the start of the next game tick: by now the panel's absence must
                    // have dissolved the aviary (D-3110), whatever the script did to the bird.
                    if (_legTicks == kGapCheckTick && Zoo::GetZooState(getGameState()).enclosures.get(a->enclosure) != nullptr)
                        violation("gap", "the aviary is still an enclosure with a panel missing");
                    if (++_legTicks > kMaxLegTicks)
                    {
                        violation("trace", "the kookaburra did not get out");
                        return true;
                    }
                    if (a->state == Zoo::AnimalState::unhoused && a->subState != 0)
                        return false;
                    const auto tile = TileOf({ a->x, a->y });
                    if (tile != _legTarget)
                        violation("trace", "the kookaburra stopped at " + TileName(tile) + ", not " + TileName(_legTarget));
                    const auto& seen = _visited[escapee];
                    if (std::find(seen.begin(), seen.end(), kGapTile) == seen.end())
                        violation("trace", "the kookaburra did not leave through the gap tile " + TileName(kGapTile));
                    return true;
                };
            }

            // ---- one sample ---------------------------------------------------------------------------------------

            static Pose PoseOf(const Zoo::Animal& a)
            {
                const bool drawn = a.x != kLocationNull && a.spriteData.spriteRect.getWidth() > 0;
                return { a.x, a.y, a.z, drawn, static_cast<int>(a.anim), a.frame, static_cast<int>(a.state) };
            }

            void sample(Actor actor, const Zoo::Animal& a)
            {
                const auto tick = getGameState().currentTicks;
                if (_last.has_value() && (*_last)["gameTick"].get<uint32_t>() == tick)
                    return; // no game tick since the last sample (paused, or a fast frame)
                const auto pose = PoseOf(a);
                const CoordsXY at{ a.x, a.y };
                const auto tile = TileOf(at);
                _visited[actor].push_back(tile);
                json_t s = baseSample(actor, tick, pose, tile);
                s["ground"] = Zoo::WalkingZ(at);
                const auto shadow = Zoo::FlierShadowPosition(a);
                s["shadow"] = shadow.has_value() ? json_t::array({ shadow->x, shadow->y, shadow->z }) : json_t(nullptr);
                s["flying"] = a.state == Zoo::AnimalState::flying;
                if (a.state == Zoo::AnimalState::flying && a.hasValidFlight())
                {
                    const Zoo::FlightPlan plan{ a.flightFrom, a.flightTo, a.flightSteps, a.flightArc, a.flightCeiling };
                    s["planZ"] = Zoo::FlightPosition(plan, a.flightStep).z;
                    s["limitZ"] = std::max({ plan.ceiling, plan.from.z, plan.to.z });
                }
                s["perchTop"] = perchTop(a, tile) >= 0 ? json_t(perchTop(a, tile)) : json_t(nullptr);
                const bool sampled = saveFrame(actor, s);
                (void)sampled;
                check(actor, a, s);
                _trace.push_back(s);
                _last = s;
            }

            void sampleGuest(const Guest& g)
            {
                const auto tick = getGameState().currentTicks;
                if (_last.has_value() && (*_last)["gameTick"].get<uint32_t>() == tick)
                    return;
                const bool drawn = g.x != kLocationNull && g.spriteData.spriteRect.getWidth() > 0;
                const Pose pose{ g.x, g.y, g.z, drawn, static_cast<int>(g.animationType), g.animationFrameNum,
                                 static_cast<int>(g.state) };
                const CoordsXY at{ g.x, g.y };
                const auto tile = TileOf(at);
                _visited[guest].push_back(tile);
                json_t s = baseSample(guest, tick, pose, tile);
                s["ground"] = TileElementHeight(at);
                saveFrame(guest, s);
                checkGuest(g, s);
                _trace.push_back(s);
                _last = s;
            }

            json_t baseSample(Actor actor, uint32_t tick, const Pose& pose, const TileCoordsXY& tile)
            {
                json_t s = { { "who", kWho[actor] }, { "gameTick", tick },  { "x", pose.x },         { "y", pose.y },
                             { "z", pose.z },        { "tileX", tile.x },   { "tileY", tile.y },     { "visible", pose.drawn },
                             { "anim", pose.anim },  { "frame", pose.frame }, { "state", pose.state }, { "file", nullptr } };
                if (const auto screen = WorldToScreen({ pose.x, pose.y, pose.z }))
                    s["screen"] = { screen->x, screen->y };
                return s;
            }

            bool saveFrame(Actor actor, json_t& s)
            {
                if (_ticks[actor]++ % kFrameEveryTicks != 0 || _frames[actor] >= kMaxFrames[actor])
                    return false;
                char name[64];
                std::snprintf(
                    name, sizeof(name), "%s/%s-%03u.png", kFrameDir[actor], kFrameDir[actor], _frames[actor]++);
                SaveScreenshot(_outDir, name);
                s["file"] = name;
                return true;
            }

            // ---- the checks ---------------------------------------------------------------------------------------

            std::string where(const json_t& s) const
            {
                return s["who"].get<std::string>() + " tick " + std::to_string(s["gameTick"].get<uint32_t>());
            }

            // Absolute facts about one animal sample, then continuity against the one before.
            void check(Actor actor, const Zoo::Animal& a, const json_t& s)
            {
                const auto at = where(s);
                const auto z = s["z"].get<int32_t>();
                const auto ground = s["ground"].get<int32_t>();
                if (!s["visible"].get<bool>())
                    violation(at, "not drawn");
                if (a.state == Zoo::AnimalState::flying)
                {
                    if (a.anim != Zoo::AnimalAnimation::fly)
                        violation(at, "flying without the fly animation");
                    if (!s.contains("planZ") || z != s["planZ"].get<int32_t>())
                        violation(at, "z " + std::to_string(z) + " is off the flight plan");
                    if (s.contains("limitZ") && z > s["limitZ"].get<int32_t>())
                        violation(at, "above the ceiling");
                    if (z > ground + Zoo::kAviaryCeilingRise)
                        violation(at, "above the aviary's net");
                }
                else
                {
                    if (a.anim == Zoo::AnimalAnimation::fly)
                        violation(at, "the fly animation while not flying");
                    const bool onPerch = !s["perchTop"].is_null() && z == s["perchTop"].get<int32_t>();
                    if (z != ground && !onPerch)
                        violation(at, "z " + std::to_string(z) + " is neither the ground nor a perch top");
                }
                // The shadow is under a flier in the air, at the ground of its own tile, and nowhere else.
                const bool inAir = a.state == Zoo::AnimalState::flying && z > ground;
                if (inAir != !s["shadow"].is_null())
                    violation(at, inAir ? "no shadow under a flier in the air" : "a shadow on a bird that is not in the air");
                if (inAir && !s["shadow"].is_null() && s["shadow"] != json_t::array({ a.x, a.y, ground }))
                    violation(at, "the shadow is not under the bird at the ground of its tile");
                if (actor == escapee && a.state == Zoo::AnimalState::unhoused && z != ground)
                    violation(at, "a loose bird off the ground");
                if (!_last.has_value() || (*_last)["who"] != s["who"])
                    return;
                const auto dt = s["gameTick"].get<uint32_t>() - (*_last)["gameTick"].get<uint32_t>();
                const auto* species = GetContext()->GetObjectManager().GetLoadedObject<Zoo::AnimalObject>(a.speciesIndex);
                const int32_t maxStep = species != nullptr ? 2 * species->getSpecies().gaits.maxStepPerTick() : 8;
                const auto step = std::abs(a.x - (*_last)["x"].get<int32_t>()) + std::abs(a.y - (*_last)["y"].get<int32_t>());
                if (step > maxStep * static_cast<int32_t>(dt))
                    violation(at, "moved " + std::to_string(step) + " units in " + std::to_string(dt) + " ticks");
                const auto rise = std::abs(z - (*_last)["z"].get<int32_t>());
                if (rise > Zoo::kMaxFlightZStep * static_cast<int32_t>(dt))
                    violation(at, "changed height by " + std::to_string(rise));
                // On foot only a walk pose may change position, and a flier's only way up or down is a flight.
                if (a.state != Zoo::AnimalState::flying && rise > 0 && (*_last)["flying"].get<bool>() == false)
                    violation(at, "changed height by " + std::to_string(rise) + " without flying");
                if (a.state != Zoo::AnimalState::flying && !(*_last)["flying"].get<bool>() && step > 0
                    && a.anim != Zoo::AnimalAnimation::walk)
                    violation(at, "moved " + std::to_string(step) + " units in a standing pose");
                if (!(*_last)["visible"].get<bool>() && s["visible"].get<bool>())
                    violation(at, "hidden, then drawn again");
            }

            void checkGuest(const Guest& g, const json_t& s)
            {
                const auto at = where(s);
                if (!s["visible"].get<bool>())
                    violation(at, InAviary(TileOf({ g.x, g.y })) ? "hidden inside the aviary" : "not drawn");
                if (!_last.has_value() || (*_last)["who"] != s["who"])
                    return;
                const auto dt = static_cast<int32_t>(s["gameTick"].get<uint32_t>() - (*_last)["gameTick"].get<uint32_t>());
                const auto step = std::abs(g.x - (*_last)["x"].get<int32_t>()) + std::abs(g.y - (*_last)["y"].get<int32_t>());
                if (step > kMaxGuestStep * dt)
                    violation(at, "moved " + std::to_string(step) + " units in " + std::to_string(dt) + " ticks");
                const auto rise = std::abs(g.z - (*_last)["z"].get<int32_t>());
                if (rise > kMaxGuestZStep * dt)
                    violation(at, "changed height by " + std::to_string(rise));
                if (g.z != s["ground"].get<int32_t>())
                    violation(at, "z " + std::to_string(g.z) + " is not the path's (" + std::to_string(s["ground"].get<int32_t>())
                        + ")");
                if (!(*_last)["visible"].get<bool>() && s["visible"].get<bool>())
                    violation(at, "hidden, then drawn again");
            }

            // ---- views and stills ---------------------------------------------------------------------------------

            void view(uint8_t rotation, int8_t zoom)
            {
                if (auto* main = WindowGetMain(); main != nullptr && main->viewport != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ zoom }, false);
                    for (uint8_t turns = 0; turns < kRotations && main->viewport->rotation != rotation; turns++)
                        ViewportRotateSingle(main, 1);
                    if (main->viewport->rotation != rotation)
                        violation("view", "could not turn the camera to rotation " + std::to_string(rotation));
                    const auto at = kViewCentre.toCoordsXY();
                    WindowScrollToLocation(*main, { at, TileElementHeight(at) });
                }
                settle(kViewSettleTicks);
            }

            void still(const std::string& file)
            {
                SaveScreenshot(_outDir, file);
                json_t still = { { "file", file } };
                if (auto* main = WindowGetMain(); main != nullptr && main->viewport != nullptr)
                {
                    still["rotation"] = main->viewport->rotation;
                    still["zoom"] = static_cast<int>(static_cast<int8_t>(main->viewport->zoom));
                    const auto middle = kViewCentre.toCoordsXY();
                    if (const auto screen = WorldToScreen({ middle, TileElementHeight(middle) }))
                        still["centre"] = { screen->x, screen->y };
                }
                _stills.push_back(std::move(still));
                settle(2);
            }

            void finish()
            {
                for (size_t i = 0; i < actorCount; i++)
                    if (_frames[i] == 0)
                        violation("trace", std::string(kWho[i]) + " was never captured");
                const json_t out = {
                    { "trace", _trace }, { "stills", _stills }, { "staged", _staged }, { "violations", _violations }
                };
                std::ofstream(_outDir / "m21c.json") << out.dump(1) << '\n';
                Log("wrote m21c.json (" + std::to_string(_trace.size()) + " samples, " + std::to_string(_violations.size())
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

    std::unique_ptr<ITour> CreateM21cTour(std::filesystem::path outDir)
    {
        return std::make_unique<M21cTour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
