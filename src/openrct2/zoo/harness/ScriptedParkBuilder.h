/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../Identifiers.h"
#include "../../core/Money.hpp"
#include "../../world/Location.hpp"
#include "../aquarium/HouseResearch.h"
#include "../aquarium/TankKind.h"
#include "../layout/TerrainGrid.h"
#include "../lifecycle/Lifecycle.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct IContext;
    enum class TrackElemType : uint16_t;
} // namespace OpenRCT2

namespace OpenRCT2::GameActions
{
    class GameAction;
}

namespace OpenRCT2::Scenario
{
    enum class Category : uint8_t;
    struct Objective;
} // namespace OpenRCT2::Scenario

namespace OpenRCT2::Zoo
{
    struct AnimalNeeds;
    enum class AnimalCondition : uint8_t;

    // M31 (D-3803): the needs an inherited animal is set to; an empty field keeps the animal's own value.
    struct AnimalNeedsPatch
    {
        std::optional<uint8_t> food;
        std::optional<uint8_t> water;
        std::optional<uint8_t> space;
        std::optional<uint8_t> enrichment;
        std::optional<uint8_t> habitat;
        std::optional<uint8_t> social;
    };

    struct ScriptedParkResult
    {
        bool success{};
        std::string error;
        // M18: the rides and shops built, in the order ride() and shop() made them.
        std::vector<RideId> rides;
        // M18: the guests boardRiders() sent to a ride, in the order they were made.
        std::vector<EntityId> riders;
    };

    /**
     * Builds a park the way a player would: every map mutation is a GameAction run
     * through GameActions::Execute, so action listeners, finance and validation all
     * see it. Calls chain; the first failure stops all later steps and is reported
     * by finish(). The build runs in the scenario-editor scene (construction off owned
     * land, entrances and spawns are editor-only) and finish() leaves the game in the
     * playing scene.
     *
     * Tile arguments are tile coordinates. `land height` is in land-height units
     * (kCoordsZStep * 2 world units each, as LandSetHeightAction takes them).
     */
    class ScriptedParkBuilder
    {
    public:
        static constexpr std::string_view kDefaultFenceObject = "rct2.scenery_wall.wpf";
        static constexpr std::string_view kDefaultSpecies = "zoo.animal.capybara";
        // The pen species map() loads, so a scripted park offers each one to the placement tool. The otter, penguin and
        // birds are not here: they need a water exhibit or an aviary, and the exhibit fixtures load them on demand
        // (loadSpeciesObject). Add a new pen species to this list.
        static constexpr std::array<std::string_view, 14> kSpeciesObjects = {
            kDefaultSpecies,
            "zoo.animal.flamingo",
            "zoo.animal.giant_tortoise",
            "zoo.animal.meerkat",
            "zoo.animal.zebra",
            "zoo.animal.ring_tailed_lemur",
            "zoo.animal.red_panda",
            "zoo.animal.giraffe",
            "zoo.animal.red_kangaroo",
            "zoo.animal.lion",
            "zoo.animal.elephant",
            "zoo.animal.gorilla",
            "zoo.animal.white_rhino",
            "zoo.animal.tiger", // a pond-pen swimmer; the polar bear, like the otter, needs a water exhibit and loads on demand
        };
        // M24 (D-3415): with the aquarium's tank species, which every zoo park loads; unloading all of these leaves a
        // park with no species, as an upstream one. M27 (D-3751) and M28 (D-3760) add the houses' display species.
        static constexpr size_t kEverySpeciesCount = kSpeciesObjects.size() + 4 + kHouseSpeciesCount;
        static constexpr std::array<std::string_view, kEverySpeciesCount> kEverySpeciesObject = [] {
            std::array<std::string_view, kEverySpeciesCount> all{};
            size_t next = 0;
            for (const auto id : kSpeciesObjects)
                all[next++] = id;
            for (const auto id : { "zoo.animal.clownfish", "zoo.animal.moon_jelly", "zoo.animal.giant_pacific_octopus",
                                   "zoo.animal.blacktip_reef_shark" })
                all[next++] = id;
            for (const auto& step : kHouseResearchOrder)
                for (const auto id : step.species)
                    all[next++] = id;
            return all;
        }();

        // build: a fresh park, made in the scenario-editor scene. attach (D-1711): plays on the running
        // park as a player would, in the playing scene, with no reset (map() is refused).
        enum class Mode : uint8_t
        {
            build,
            attach,
        };

        ScriptedParkBuilder(GameState_t& gameState, IContext& context, Mode mode = Mode::build);
        ~ScriptedParkBuilder();
        ScriptedParkBuilder(const ScriptedParkBuilder&) = delete;
        ScriptedParkBuilder& operator=(const ScriptedParkBuilder&) = delete;

        // Fresh map of the given size with the minimal open-object set loaded.
        ScriptedParkBuilder& map(int32_t width, int32_t height);
        ScriptedParkBuilder& flatLand(uint8_t landHeight);
        // M25 (D-3701): sets every interior tile's height and slope from a settled terrain grid, through
        // LandSetHeightAction, in the same row-major order and with the same skip rule as flatLand. The grid must be
        // the map's size. Needs the whole map before land is owned or built on (call it right after map()).
        ScriptedParkBuilder& terrain(const Layout::TerrainGrid& grid);
        // M25 (D-3703): floods `tile` to `level` (land-height units) when its surface is below it; a tile at or above
        // the level is left dry. Water strips walls, so call it before any fence.
        ScriptedParkBuilder& water(const TileCoordsXY& tile, uint8_t level);
        // True once any step has failed; finish() reports the first failure.
        bool failed() const;
        ScriptedParkBuilder& ownAll();
        // Gives up ownership of the inclusive tile rectangle [from, to] (e.g. under a peep spawn).
        ScriptedParkBuilder& unown(const TileCoordsXY& from, const TileCoordsXY& to);
        ScriptedParkBuilder& parkEntrance(const TileCoordsXY& tile, Direction direction);
        // Guests spawn here facing `direction`; the tile must hold a path and lie outside the park.
        ScriptedParkBuilder& peepSpawn(const TileCoordsXY& tile, Direction direction);
        // Straight line, inclusive of both ends. Tiles that already hold a path are skipped. M25 (D-3707): a tile on a
        // one-side slope along the line gets a sloped piece; a corner or valley slope, or a slope the line crosses
        // sideways, refuses the whole line before any of it is laid.
        ScriptedParkBuilder& pathLine(const TileCoordsXY& from, const TileCoordsXY& to);
        // M29 (D-3776): a straight run of flat path at `deckHeight` land-height units (even), whatever the ground is, with the
        // default surface and railings. The engine joins it to a path of the same height at either end.
        ScriptedParkBuilder& bridgeLine(const TileCoordsXY& from, const TileCoordsXY& to, uint8_t deckHeight);
        // The same, laid as a queue line (kQueueSurfaceObject, loading it when needed; D-3530).
        ScriptedParkBuilder& queueLine(const TileCoordsXY& from, const TileCoordsXY& to);
        // One wall on `edge` of `tile`.
        // `colours` (primary, secondary, tertiary RCT2 colour indices) override the wall's default colour.
        ScriptedParkBuilder& fence(
            const TileCoordsXY& tile, Direction edge, std::string_view wallObject = kDefaultFenceObject,
            std::optional<std::array<uint8_t, 3>> colours = std::nullopt);
        // Removes the wall on `edge` of `tile` (e.g. to open a pen after animals are in it).
        ScriptedParkBuilder& removeFence(const TileCoordsXY& tile, Direction edge);
        // Places a full-tile small scenery object (SmallSceneryPlaceAction) facing `direction`,
        // loading the object first. Used for troughs and enrichment items inside enclosures.
        ScriptedParkBuilder& scenery(const TileCoordsXY& tile, std::string_view sceneryObject, Direction direction = 0);
        // M29 (D-3777): like scenery(), but the object stands at the ground height under it (the action's z of 0, as when a
        // player places it), so a slope-safe object can stand on a sloped tile, where scenery() (at the tile's lowest
        // corner) is refused. `quadrant` (0..3) is where a quarter-tile object stands; a full-tile object ignores it.
        ScriptedParkBuilder& sceneryOnGround(
            const TileCoordsXY& tile, std::string_view sceneryObject, Direction direction = 0, uint8_t quadrant = 0);
        // M29 (D-3777): whether small scenery `sceneryObject` (loaded first) can only stand on flat ground
        // (SmallSceneryFlag::requiresFlatSurface). The build fails when it is not a small scenery object.
        bool sceneryNeedsFlatGround(std::string_view sceneryObject);
        // M29 (D-3778): the tiles a large scenery object covers, as offsets in tiles from its origin tile (loading the object
        // first). The build fails when it is not a large scenery object.
        std::vector<TileCoordsXY> largeSceneryTiles(std::string_view sceneryObject);
        // M29 (D-3778): a large scenery piece (LargeSceneryPlaceAction) turned to `direction`, its origin tile at `tile`, at the
        // height of the ground under it. Its tiles must lie on level ground at one height.
        // `colours` (primary, secondary, tertiary RCT2 colour indices) replace the neutral white, grey and white.
        ScriptedParkBuilder& largeScenery(
            const TileCoordsXY& tile, std::string_view sceneryObject, Direction direction = 0,
            std::optional<std::array<uint8_t, 3>> colours = std::nullopt);
        // A footpath addition (bench, bin, lamp, donation box) on the path already at `tile`.
        ScriptedParkBuilder& pathAddition(const TileCoordsXY& tile, std::string_view additionObject);
        // Gives the inclusive tile rectangle [from, to] another terrain surface (SurfaceSetStyleAction),
        // loading the surface object first. Edges are left alone.
        ScriptedParkBuilder& surface(const TileCoordsXY& from, const TileCoordsXY& to, std::string_view surfaceObject);
        // A pond on one tile: the land drops one step (LandSetHeightAction, which clears walls on the tile) and
        // water fills it to the old surface (WaterSetHeightAction), level with the ground around it.
        ScriptedParkBuilder& pond(const TileCoordsXY& tile);
        // The same, `depthSteps` land steps deep (M21): two or more is deep water a swimmer can use, one is the pond above.
        ScriptedParkBuilder& pool(const TileCoordsXY& tile, uint8_t depthSteps);
        // The land dug `depthSteps` land steps down and left dry: a trench, a dry moat's bed (M26). Lowering the land
        // removes any wall on the tile.
        ScriptedParkBuilder& trench(const TileCoordsXY& tile, uint8_t depthSteps);
        // Walls around the rectangle like fenceRect, with `glassObject` on the side facing `glassSide` (M21): a water
        // exhibit's viewing pane. `fenceObject` closes the other three sides.
        ScriptedParkBuilder& exhibitRect(
            const TileCoordsXY& from, const TileCoordsXY& to, std::string_view fenceObject, std::string_view glassObject,
            Direction glassSide);
        // Walls around the outside edges of the inclusive tile rectangle [from, to].
        ScriptedParkBuilder& fenceRect(
            const TileCoordsXY& from, const TileCoordsXY& to, std::string_view wallObject = kDefaultFenceObject);
        // Switches the park to pay-at-the-gate and sets the admission price.
        ScriptedParkBuilder& entranceFee(money64 fee);
        ScriptedParkBuilder& openPark();
        // Places one animal (AnimalPlaceAction) on `tile`, which must lie inside a closed fence.
        // Loads the species object first. Without `sex` it gets the rarer one in its pen (D-1904).
        ScriptedParkBuilder& animal(
            const TileCoordsXY& tile, std::string_view species = kDefaultSpecies, std::optional<AnimalSex> sex = std::nullopt);
        // Sells one animal (AnimalSellAction, M9): it leaves the park for its sale value.
        ScriptedParkBuilder& sellAnimal(EntityId animal);
        // Hires a zookeeper (StaffHireNewAction, auto-positioned): the hire action drops it on a
        // random park footpath using ScenarioRand, so seed before building for a repeatable park.
        ScriptedParkBuilder& zookeeper();
        // Hires a vet the same way (M11, D-2110).
        ScriptedParkBuilder& vet();
        // Hires a mechanic the same way (M30, D-3789). In a park with the ride menu off the game allows one only once a
        // ride that can break down is built.
        ScriptedParkBuilder& mechanic();

        /**
         * Puts each species in the research lists as an animal item (D-1704): `invented` ones are
         * available at once, `uninvented` ones wait for research. Loads the objects first and turns on
         * the module research priority. Species named in neither list stay as they are.
         */
        ScriptedParkBuilder& researchAnimals(
            std::span<const std::string_view> invented, std::span<const std::string_view> uninvented);
        // M12 (D-2209): leaves species out of the park being built: their objects are unloaded and their research
        // items dropped, so the park neither offers nor saves them. Refused while an animal of one is in the park.
        ScriptedParkBuilder& unloadSpecies(std::span<const std::string_view> species);
        // Research funding level (RESEARCH_FUNDING_*), through ParkSetResearchFundingAction.
        ScriptedParkBuilder& researchFunding(uint8_t level);

        // Scenario name (also the park's name), details and category, written as the editor's options window
        // writes them.
        ScriptedParkBuilder& scenarioInfo(std::string_view name, std::string_view details, Scenario::Category category);
        ScriptedParkBuilder& objective(const Scenario::Objective& objective);
        // Starting cash, bank loan and loan limit (ScenarioSetSettingAction).
        ScriptedParkBuilder& finances(money64 cash, money64 loan, money64 maxLoan);
        // D-3793: starts a marketing campaign through ParkMarketingAction, paid from the park's cash. `item` is the ride
        // (RideId::ToUnderlying) of a ride campaign or the ShopItem of a food or drink one; otherwise it is ignored.
        ScriptedParkBuilder& marketing(int32_t type, int32_t item, int32_t weeks);
        // D-3793: the id of the `index`th ride built so far (in the order the builder made them), if there is one.
        std::optional<RideId> builtRide(size_t index) const;
        // A dung pile in the middle of `tile`, as a species leaves one: an inherited zoo's neglect.
        ScriptedParkBuilder& dung(const TileCoordsXY& tile, std::string_view species);
        // The condition an inherited zoo's animals are in: every animal's needs (space included; the sim
        // recomputes it) set to `needs`, and its welfare to match.
        ScriptedParkBuilder& animalCondition(const AnimalNeeds& needs);

        // M31 (D-3803): a rundown zoo, set per animal. The ids of every animal now in the park, in id order.
        std::vector<EntityId> animalIds() const;
        // Each listed animal's health is `health`, and its welfare follows.
        ScriptedParkBuilder& animalHealth(std::span<const EntityId> animals, uint8_t health);
        // The first `ill` of the listed animals (in id order) are ill from today.
        ScriptedParkBuilder& animalIllness(std::span<const EntityId> animals, uint32_t ill);
        // Each listed animal's needs take the patch's fields, and its welfare follows.
        ScriptedParkBuilder& animalNeeds(std::span<const EntityId> animals, const AnimalNeedsPatch& needs);

        // M12 (D-2209): more of an inherited zoo's troubles (M11 care), written as a save would carry them.
        // The first `count` animals of `species` without a condition (in id order) have `condition` from today.
        ScriptedParkBuilder& animalCare(std::string_view species, uint32_t count, AnimalCondition condition);
        // Every trough in the inclusive tile rectangle [from, to] is empty (D-2105).
        ScriptedParkBuilder& dryTroughs(const TileCoordsXY& from, const TileCoordsXY& to);
        // The newest animal of `species` is loose on `to`, outside every pen, with the tile it stood on as its home
        // (D-2111).
        ScriptedParkBuilder& escapee(std::string_view species, const TileCoordsXY& to);

        // M18 rides and shops (any mode). ride() creates a ride from a ride object (loading it when needed) and makes it
        // the current ride; track, rideEntrance, rideExit, openRide and boardRiders act on the current ride.
        ScriptedParkBuilder& ride(std::string_view objectId);
        // One piece of the current ride's track, its origin on `tile` at world height `z`.
        ScriptedParkBuilder& track(TrackElemType piece, const TileCoordsXY& tile, Direction direction, int32_t z);
        // Pieces laid end to end, each from where the last one ended, as a track design is laid out; `z` is the height
        // the run starts at. A run that ends where it started closes the circuit.
        ScriptedParkBuilder& trackRun(
            std::span<const TrackElemType> pieces, const TileCoordsXY& tile, Direction direction, int32_t z);
        // The current ride's entrance or exit for its first station, on `tile` next to the station.
        ScriptedParkBuilder& rideEntrance(const TileCoordsXY& tile);
        ScriptedParkBuilder& rideExit(const TileCoordsXY& tile);
        // Opens the current ride at `price`.
        ScriptedParkBuilder& openRide(money64 price = 0);
        // Sets the current ride's price (M30), through the game's price action; a ride already at `price` is left alone.
        ScriptedParkBuilder& ridePrice(money64 price);
        // Names the current ride through the game's rename action (M28, D-3763); the build fails if the game refuses it.
        ScriptedParkBuilder& rideName(const std::string& name);
        // A shop or stall from `objectId` on `tile`, facing `direction`, open at its default prices; it becomes the
        // current ride.
        ScriptedParkBuilder& shop(std::string_view objectId, const TileCoordsXY& tile, Direction direction);
        // Ride objects to put on the research lists (loading them when needed), replacing any items they had.
        ScriptedParkBuilder& researchRides(
            std::span<const std::string_view> invented, std::span<const std::string_view> uninvented);
        // `count` guests on the path tile `from`, each heading for the current ride through the guests' own pathfinding
        // and boarding code, with cash and no intensity or nausea limit (no ambient spawns).
        ScriptedParkBuilder& boardRiders(const TileCoordsXY& from, uint32_t count);
        // D-3792: a guest standing in the park at each of `positions` (on footpaths; each settles onto its path), counted as
        // in the park and not heading for it. Their looks and needs come from Guest::generate, so they draw on ScenarioRand.
        // The build fails when there are no positions: a layout that asks for guests with nowhere to stand is wrong.
        ScriptedParkBuilder& startingGuests(std::span<const CoordsXYZ> positions);
        // M24: makes a ride already in the park the current one, so an attached builder can send riders to it. It is
        // listed in the result's rides.
        ScriptedParkBuilder& currentRide(RideId rideId);
        // M24: a tank of `kind` in the current ride (an aquarium), bought through the game action.
        ScriptedParkBuilder& aquariumTank(DisplayKind kind);
        // M24: `count` of `species` (loading its object when needed) into tank `tank` of the current ride, bought through
        // the game action.
        ScriptedParkBuilder& stockTank(uint8_t tank, std::string_view species, int16_t count);

        // Loads one object into a free slot (any mode). Loading a species makes the park a zoo park (D-1801).
        ScriptedParkBuilder& loadObject(std::string_view objectId);
        // Loads the scenery group `groupId` and every object it lists, except upstream door walls (D-3532: a door is a
        // strength-0 wall, an open edge to the enclosure detector, so a pen fenced with one would let its animals out).
        // The group is invented with its members when the park is finished, or waits on the research list (see
        // uninventedSceneryGroup).
        ScriptedParkBuilder& loadSceneryGroup(std::string_view groupId);
        // The park's ridesEnabled flag (D-1802), written directly: M8 has no action or window that sets it.
        ScriptedParkBuilder& ridesEnabled(bool enabled);
        // The park's saved open-art flag (D-2825), written directly. Set it after map() and before ride(): the zoo's own
        // carousel and monorail are built only in an open-art park (D-3471).
        ScriptedParkBuilder& openArtOnly(bool enabled);
        // Leaves the scenery group `groupId` uninvented when the park is finished (M23, D-3315): on the uninvented
        // research list, its members not invented. Every other loaded group is invented, as before.
        ScriptedParkBuilder& uninventedSceneryGroup(std::string_view groupId);
        // M31 S10: the view the park opens on, centred on `tile` at its ground height, at the default zoom and rotation.
        // map() resets it to the map's north corner; only a park that wants another opening view calls this, so the
        // scripted starters keep theirs.
        ScriptedParkBuilder& openOn(const TileCoordsXY& tile);
        // D-3832: at finish(), gate the animal houses and the aquarium on the species that can live in them (see
        // HouseResearchGate.h): a building starts available only with a species available, else it is researched just
        // ahead of the first species it holds, else it leaves the scenario. A builder that never asks keeps every loaded
        // house available.
        ScriptedParkBuilder& gateHouseResearch();
        ScriptedParkResult finish();

    private:
        bool canContinue() const;
        ScriptedParkBuilder& layPath(const TileCoordsXY& from, const TileCoordsXY& to, std::string_view surfaceObject);
        void fail(std::string message);
        void inventSceneryGroups();
        void inventAquarium();
        void applyHouseGate();
        bool execute(const GameActions::GameAction& action, std::string_view what);
        int32_t surfaceZ(const TileCoordsXY& tile);
        // `isOnGround`: the action takes its height from the ground (z 0) instead of the tile's lowest corner.
        ScriptedParkBuilder& placeScenery(
            const TileCoordsXY& tile, std::string_view sceneryObject, Direction direction, uint8_t quadrant, bool isOnGround);
    // The base z of the wall on `edge` of `tile`, or the surface z when there is none.
    int32_t wallZ(const TileCoordsXY& tile, Direction edge);

        bool rideEntranceOrExit(const TileCoordsXY& tile, bool isExit);

        GameState_t& _gameState;
        IContext& _context;
        Mode _mode;
        std::string _error;
        bool _finished{};
        std::vector<RideId> _rides;
        std::vector<EntityId> _riders;
        std::vector<std::string> _uninventedGroups;
        bool _gateHouses{ false };
    };
} // namespace OpenRCT2::Zoo
