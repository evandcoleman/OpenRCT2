/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Money.hpp"
#include "../../ride/ted/TrackElemType.h"
#include "../../scenario/ScenarioCategory.h"
#include "../../world/Location.hpp"
#include "../aquarium/TankKind.h"
#include "../enclosure/MoatEdge.h"
#include "../lifecycle/Lifecycle.h"
#include "../scenario/ZooObjectives.h"
#include "TerrainGrid.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2::Zoo::Layout
{
    // M25 (D-3700): a park layout file as plain values. ParseLayout makes one from JSON; BuildLayoutPark builds the park
    // from it. Tiles are [x, y], rects are inclusive [x0, y0, x1, y1], heights are land-height units, money is in
    // pounds in the file and money64 here.

    // One validation or build problem: where it is in the file (`$.pens[3].rects[0]`) and what is wrong.
    struct LayoutError
    {
        std::string path;
        std::string message;

        bool operator==(const LayoutError&) const = default;
    };

    // The most errors a parse reports; a file with more is cut off after this many.
    constexpr size_t kMaxLayoutErrors = 50;

    // The RNG state a layout park is built with unless the file gives one: the starter scenarios' (kSaveSeed0/1).
    constexpr std::array<uint32_t, 2> kDefaultLayoutSeed{ 0x5EED0001, 0x5EED0002 };
    constexpr uint8_t kDefaultBaseHeight = 14;

    struct LayoutHeightmap
    {
        std::string png; // relative to the layout file, inside its directory
        TileCoordsXY origin{ 1, 1 };
        int32_t low{};
        int32_t high{};
    };

    struct LayoutRegion
    {
        TileRect rect;
        bool isRelative{};
        int32_t value{};
    };

    struct LayoutTerrain
    {
        int32_t baseHeight{ kDefaultBaseHeight };
        std::optional<LayoutHeightmap> heightmap;
        std::vector<LayoutRegion> regions;
    };

    // M29 (D-3774, D-3775): a body is its rects together with the tiles its polygons cover. A polygon is a ring of tile
    // corners (see RasterisePolygon). `shore` smooths the banks round the body down to it (opt-in, so older layouts build
    // as they did).
    struct LayoutWater
    {
        int32_t level{};
        std::vector<TileRect> rects;
        std::vector<std::vector<TileCoordsXY>> polygons;
        bool shore{};
    };

    struct LayoutEntrance
    {
        TileCoordsXY tile;
        Direction facing{};
        // D-3790: the JSON path it was read from (`$.entrance`, or `$.entrances[i]`), which errors about it name.
        std::string path{ "$.entrance" };
    };

    // M29 (D-3776): a path run built as a flat deck at an absolute height (land-height units, even) instead of on the
    // ground. Every tile from `from` to `to` is deck, with a landing path one tile past each end.
    struct LayoutBridge
    {
        int32_t height{};
    };

    struct LayoutPath
    {
        TileCoordsXY from;
        TileCoordsXY to;
        bool isQueue{};
        std::optional<LayoutBridge> bridge;
    };

    struct LayoutSpawn
    {
        TileCoordsXY tile;
        Direction facing{};
    };

    struct LayoutScenario
    {
        std::string name;
        std::string details;
        Scenario::Category category{ Scenario::Category::beginner };
        ZooObjectiveSpec objective;
    };

    struct LayoutGate
    {
        TileCoordsXY tile;
        Direction edge{};
        std::string object;
    };

    struct LayoutHabitat
    {
        uint32_t troughs{};
        uint32_t enrichment{};
        uint32_t foliage{};
        uint32_t ponds{};
    };

    // A water exhibit's pool: every tile of `rects` is dug `depth` land steps, and the pen's `glass` side is a viewing
    // pane (single-rect pens only).
    struct LayoutPool
    {
        std::vector<TileRect> rects;
        uint8_t depth{};
        std::optional<Direction> glass;
    };

    // M31 (D-3803): needs a layout sets on an entry's animals; a missing field keeps the spawn value (space is recomputed
    // by the sim anyway).
    struct LayoutAnimalNeeds
    {
        std::optional<uint8_t> food;
        std::optional<uint8_t> water;
        std::optional<uint8_t> space;
        std::optional<uint8_t> enrichment;
        std::optional<uint8_t> habitat;
        std::optional<uint8_t> social;
    };

    // M31 (D-3803): the condition an entry's animals start in: `ill` of them ill (never above the entry's count).
    struct LayoutAnimalState
    {
        uint32_t ill{};
        std::optional<uint8_t> health;
        std::optional<LayoutAnimalNeeds> needs;
    };

    struct LayoutAnimals
    {
        std::string species;
        uint32_t count{};
        std::optional<AnimalSex> sex;
        std::optional<LayoutAnimalState> state;
    };

    // M26 (D-3744): the door a net pen holds where a layout path crosses its barrier.
    struct LayoutDoor
    {
        std::string object;
    };

    // M29 (D-3777): what a scatter plants and how thickly. Shared by the top-level `scatter[]` and a pen's own `scatter`.
    struct LayoutScatterObject
    {
        std::string id;
        uint32_t weight{ 1 };
    };

    struct LayoutScatterSpec
    {
        std::vector<LayoutScatterObject> objects;
        double density{};
        uint32_t seed{};
    };

    struct LayoutPen
    {
        std::vector<TileRect> rects;
        std::string barrier;
        std::optional<LayoutGate> gate;
        std::optional<LayoutDoor> door;
        std::string surface;
        LayoutHabitat habitat;
        std::optional<LayoutPool> pool;
        std::vector<LayoutAnimals> animals;
        // M29 (D-3777): small scenery over the pen's free tiles, slope-safe objects included.
        std::optional<LayoutScatterSpec> scatter;
        // M31 (D-3803): dung piles left on seeded pen tiles, the first animal entry's species'. 0 = none.
        uint32_t dung{};
    };

    // M26 (D-3742): an exhibit house. Its 3x3 footprint's north-west tile is `tile`; `facing` is the side its doors are
    // on; the entrance and the exit stand just outside the footprint on that side.
    struct LayoutDisplaySpecies
    {
        std::string species;
        uint32_t count{};
    };

    struct LayoutDisplay
    {
        DisplayKind kind{};
        std::vector<LayoutDisplaySpecies> species;
    };

    struct LayoutHouse
    {
        std::string object;
        TileCoordsXY tile;
        Direction facing{};
        // M28 (D-3763): the ride's name, set through the game's rename action; unnamed houses keep the default name.
        std::optional<std::string> name;
        std::vector<LayoutDisplay> displays;
    };
    // The longest a ride name may be, in characters: the ride rename window truncates to this many code points
    // (kUserStringMaxLength).
    constexpr size_t kMaxHouseNameCharacters = 32;

    // M26 (D-3743): a trench (dry) or a flooded strip (water) that stands in for a fence on the pen edges that face it. The
    // builder cuts every tile `depth` land steps below the ground it stands on (water: below `level`).
    // Land-height units in one land step: a moat of depth d is cut 2d units deep.
    constexpr int32_t kMoatStepUnits = 2;
    constexpr uint8_t kDefaultMoatDepth = 2;
    constexpr size_t kMaxHouseDisplays = 6;

    struct LayoutMoat
    {
        MoatKind kind{};
        std::vector<TileRect> rects;
        uint8_t depth{ kDefaultMoatDepth };
        int32_t level{}; // water only: the surface, in land-height units
    };

    struct LayoutScenery
    {
        TileCoordsXY tile;
        std::string object;
        Direction facing{};
    };

    // M29 (D-3777): a scatter never plants on a path, pen, house, footprint, shop or water tile, on an explicit `scenery[]`
    // tile, at the entrance, a peep spawn or unowned land. Each flag here says whether it also keeps `margin` tiles
    // (Chebyshev) clear round that kind of thing.
    struct LayoutScatterAvoid
    {
        bool paths{ true };
        bool pens{ true };
        bool houses{ true };
        bool footprints{ true };
        bool water{ true };
        bool shops{ true };
        int32_t margin{};
    };

    // M29 (D-3777): scenery strewn over `rects` or over the tiles of `polygon` (a ring of tile corners, as for water),
    // deterministic from the seed.
    struct LayoutScatter
    {
        std::vector<TileRect> rects;
        std::optional<std::vector<TileCoordsXY>> polygon;
        LayoutScatterSpec spec;
        LayoutScatterAvoid avoid;
    };

    // M29 (D-3778): a reserved building footprint, filled with large scenery `pieces` (scanned row-major, the largest piece
    // first, turned to `facing`); leftover tiles get `wall` on the footprint's outer edges. A house inside it stays clear.
    // `colours` (optional) are RCT2 colour indices (0..31) for the pieces and the wall (primary, secondary, tertiary); without
    // them the pieces take white, grey and white, and the wall its default colour. `wallColours` (optional, the same form)
    // colours the wall alone; without it the wall takes `colours`.
    struct LayoutFootprint
    {
        TileRect rect;
        std::vector<std::string> pieces;
        std::string wall; // empty: no wall
        Direction facing{};
        std::optional<std::array<uint8_t, 3>> colours;
        std::optional<std::array<uint8_t, 3>> wallColours;
    };

    struct LayoutPathAddition
    {
        TileCoordsXY tile;
        std::string object;
    };

    struct LayoutShop
    {
        std::string object;
        TileCoordsXY tile;
        Direction facing{};
    };

    struct LayoutStaff
    {
        uint32_t zookeepers{};
        uint32_t vets{};
        // M30 (D-3789): hired after the rides, since the game offers a mechanic only once a ride can break down.
        uint32_t mechanics{};
    };

    // M30 (D-3784): a ride's track, laid piece by piece as a track design is: the first piece's origin is `start`, its base
    // is `z` (land-height units, 8 world z each) and it heads `direction`; each later piece starts where the last one
    // ended. Stations are pieces in the list.
    struct LayoutTrack
    {
        TileCoordsXY start;
        int32_t z{};
        Direction direction{};
        std::vector<TrackElemType> pieces;
    };

    // M30 (D-3784, D-3785): a tracked ride built from a ride object, its entrance and exit beside a station. It runs, and
    // guests ride it, whether or not the player's ride menu is on.
    struct LayoutRide
    {
        std::string object;
        std::optional<std::string> name;
        LayoutTrack track;
        TileCoordsXY entrance;
        TileCoordsXY exit;
        money64 price{};
        bool isOpen{ true };
    };

    // One research list edit: species or rides, offered at once (`invented`) or waiting for research (`uninvented`).
    struct LayoutResearchStep
    {
        bool isAnimals{};
        std::vector<std::string> invented;
        std::vector<std::string> uninvented;
    };

    struct LayoutResearch
    {
        uint8_t funding{ 2 }; // RESEARCH_FUNDING_NORMAL
        std::vector<std::string> uninventedSceneryGroups;
        std::vector<LayoutResearchStep> steps;
    };

    struct LayoutFinances
    {
        money64 cash{};
        money64 loan{};
        money64 maxLoan{};
    };

    // D-3792: the most guests a layout can open with.
    constexpr int64_t kMaxStartingGuests = 2000;

    // D-3793: a campaign the park opens with. `type` is the game's campaign type (ADVERTISING_CAMPAIGN_*), in the file
    // "parkEntryFree", "rideFree", "parkEntryHalfPrice", "foodOrDrinkFree", "park" or "ride". The action takes 1 to 255 weeks.
    constexpr int64_t kMinCampaignWeeks = 1;
    constexpr int64_t kMaxCampaignWeeks = 255;
    struct LayoutMarketing
    {
        uint8_t type{};
        uint8_t weeks{};
        // "ride" and "rideFree": the index into `rides[]`.
        std::optional<uint32_t> ride;
        // "foodOrDrinkFree": the ShopItem given away.
        std::optional<uint8_t> item;
    };

    struct ParkLayout
    {
        std::array<uint32_t, 2> seed{ kDefaultLayoutSeed };
        int32_t width{};
        int32_t height{};
        LayoutTerrain terrain;
        // The terrain the file describes, resolved: base height, heightmap and regions folded, the map border matched to
        // its neighbours, slopes settled. The builder lays exactly this.
        TerrainGrid settledTerrain;
        std::vector<LayoutWater> water;
        bool ownAll{ true };
        std::vector<TileRect> unown;
        // D-3790: the park entrances in file order, from `entrance` (one) or `entrances` (several).
        std::vector<LayoutEntrance> entrances;
        std::vector<LayoutPath> paths;
        std::vector<LayoutSpawn> peepSpawns;
        std::optional<LayoutScenario> scenario;
        std::vector<std::string> unloadSpecies;
        std::vector<std::string> objects;
        std::vector<std::string> sceneryGroups;
        std::vector<LayoutPen> pens;
        std::vector<LayoutMoat> moats;
        std::vector<LayoutHouse> houses;
        std::vector<LayoutScenery> scenery;
        std::vector<LayoutScatter> scatter;
        std::vector<LayoutFootprint> footprints;
        std::vector<LayoutPathAddition> pathAdditions;
        std::vector<LayoutShop> shops;
        std::vector<LayoutRide> rides;
        LayoutStaff staff;
        LayoutResearch research;
        std::optional<LayoutFinances> finances;
        std::optional<money64> entranceFee;
        // D-3792: guests put on the footpaths reachable from an entrance when the park is built; 0 adds none.
        uint32_t startingGuests{};
        // D-3793: campaigns started when the park is built, paid from `finances`.
        std::vector<LayoutMarketing> marketing;
        // D-3831: the animal houses and the aquarium are gated on the species that can live in them (see
        // ScriptedParkBuilder::gateHouseResearch). Absent: every loaded house is available, as before.
        bool gateHouses{ false };
        bool isOpen{ true };
        // M29 (D-3773): attribution for the data the layout was drawn from; kept with the layout, not written into the park.
        std::string credits;
    };

    // The wall object a pool exhibit's viewing side uses.
    constexpr const char* kLayoutGlassObject = "zoo.wall.glass";
    // M26 (D-3744): a pen whose barrier is this wall is a net pen (the parser cannot read a wall's `zooBarrier`, so the
    // net is known by its object id); its door is the net door.
    constexpr const char* kLayoutNetBarrierObject = "zoo.wall.net";
    constexpr const char* kLayoutNetDoorObject = "zoo.wall.net_door";
} // namespace OpenRCT2::Zoo::Layout
