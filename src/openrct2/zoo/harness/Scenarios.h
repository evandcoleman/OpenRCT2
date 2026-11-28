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
#include "../enclosure/EnclosureDetector.h"
#include "ScriptedParkBuilder.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace OpenRCT2::Zoo
{
    constexpr std::string_view kWoodFenceObject = "zoo.wall.fence_wood";
    constexpr std::string_view kSteelFenceObject = "zoo.wall.fence_steel";
    constexpr std::string_view kGateObject = "zoo.wall.fence_gate";
    constexpr std::string_view kSandSurfaceObject = "rct2.terrain_surface.sand";

    // One pen's residents and habitat (M6: BuildMultiPenPark lays out pens B and C from these).
    struct PenSpec
    {
        std::string_view species{};
        uint32_t animals{};
        uint32_t troughs{};
        uint32_t enrichmentItems{};
        uint32_t foliageItems{};
        uint32_t ponds{};
        std::string_view surface{};
    };
    constexpr size_t kMaxExtraPens = 2;

    // Knobs a scripted scenario exposes to `zoo-sim --set` (the object ids are fixed per scenario).
    struct ScenarioOptions
    {
        uint32_t animals{};
        uint32_t keepers{};
        money64 entranceFee{};
        // M4 habitat (D-1008): water troughs and enrichment items inside the pen, its side length
        // in tiles, and whether one fence panel is taken out after the animals are in.
        uint32_t troughs{};
        uint32_t enrichmentItems{};
        uint32_t penSize{ 5 };
        bool openPen{};
        // M5: who lives in the pen and what it is made of.
        std::string_view species{ ScriptedParkBuilder::kDefaultSpecies };
        std::string_view fence{ kWoodFenceObject };
        std::string_view surface{}; // terrain surface of the pen; empty keeps the map's grass
        uint32_t foliageItems{};    // foliage scenery (bush, tall grass, tree in turn) spread over free tiles
        uint32_t ponds{};           // flooded tiles on the row above the troughs, from the west
        // A water exhibit (M21): when > 0 the pen's inner pool (all but the rim and the two west columns) is dug this many
        // land steps deep and the pen's north side, facing the path loop, is glass instead of `fence`.
        uint8_t poolSteps{};
        std::string_view secondSpecies{}; // a second species placed after the first
        uint32_t secondAnimals{};
        // After the animals are in, the west panel on the middle row becomes a wood fence (strength 1).
        bool weakPanel{};
        bool gate{}; // the east fence panel on the middle row is a gate onto the path loop (D-1407)
        // M6 multi-pen parks: pen A is the options above; these pens follow it along the spine.
        std::array<PenSpec, kMaxExtraPens> extraPens{};
        uint32_t extraPenCount{};
        bool donationBoxes{}; // a donation box on every spine tile that faces a pen (D-1507)
        // M9: whether the park opens to guests (the three-year lifecycle runs keep it closed, D-1911), and
        // whether every animal is placed female (a pen with no male to breed with).
        bool parkOpen{ true };
        bool allFemale{};
        // M11: vets hired; a fence breach (the west middle panel of a single-pen park comes out at the start of run
        // day breachFromDay, 0 = none, and goes back at the start of breachToDay, 0 = never); the illness chance
        // multiplier.
        uint32_t vets{};
        uint32_t breachFromDay{};
        uint32_t breachToDay{};
        uint8_t illnessBoost{ 1 };
    };

    // A change a scenario makes to its own park at the start of a run day (M11: a breach and its repair), played
    // through game actions like a player step.
    struct ScenarioEvent
    {
        uint32_t day{};
        std::string name;
        std::function<void(ScriptedParkBuilder&)> act;
    };

    // Where a pen's habitat goes (LayOutPen) before it is placed.
    struct PenLayout
    {
        TileCoordsXY min;
        TileCoordsXY max;
        std::vector<TileCoordsXY> troughs;
        std::vector<TileCoordsXY> enrichment;
        std::vector<TileCoordsXY> ponds;
        std::vector<TileCoordsXY> foliage;
        // M25 (D-3705): a pen of several rectangles lists its tiles here, row-major. `min` and `max` are then the
        // first rectangle's corners, where troughs, enrichment, ponds and animals go. Empty for a single rectangle.
        std::vector<TileCoordsXY> tiles{};
    };

    // M25 (D-3705): one inclusive rectangle of a shaped pen.
    struct PenRect
    {
        TileCoordsXY min;
        TileCoordsXY max;
    };

    // One wall position: `edge` of `tile`, as ScriptedParkBuilder::fence takes it (0 = -x, 1 = +y, 2 = +x, 3 = -y).
    struct PenEdge
    {
        TileCoordsXY tile;
        Direction edge;

        bool operator==(const PenEdge&) const = default;
    };

    constexpr std::string_view kTroughObject = "zoo.scenery_small.water_trough";
    constexpr std::string_view kEnrichmentLogObject = "zoo.scenery_small.enrichment_log";
    // D-1507: a lamp-style footpath addition flagged isDonationBox.
    constexpr std::string_view kDonationBoxObject = "zoo.footpath_addition.donation_box";
    constexpr uint32_t kMinPenSize = 2;
    // A pen over 5x5 (M9's 6x6 breeding pens, round 2's 8x8 and 9x9 pool exhibits for the crocodile and the hippo, whose
    // land share needs a big pool, D-3655) widens BuildPenPark's path loop by a tile a side; up to 5x5 it is unchanged.
    // M25 (D-3704): up to 32, whose 1024 tiles are exactly what the enclosure detector accepts.
    constexpr uint32_t kMaxPenSize = 32;
    static_assert(kMaxPenSize * kMaxPenSize <= kDefaultMaxEnclosureTiles, "a square pen at the cap must stay one enclosure");
    // Scenery slots inside a pen: troughs fill the south row from the east, enrichment the north row.
    constexpr uint32_t kMaxPenItems = kMinPenSize;
    constexpr uint32_t kMaxPonds = kMaxPenSize - 2;
    constexpr uint32_t kMaxFoliageItems = kMaxPenSize * kMaxPenSize;
    constexpr std::array<std::string_view, 3> kFoliageObjects = {
        "zoo.scenery_small.bush",
        "zoo.scenery_small.tall_grass",
        "zoo.scenery_small.tree",
    };

    // Troughs fill the south row from the east, enrichment the north row from the east, ponds the row above
    // the troughs from one tile in from the west; foliage spreads evenly over the tiles left, skipping `keepClear`.
    PenLayout LayOutPen(
        const TileCoordsXY& min, int32_t side, const PenSpec& spec, std::optional<TileCoordsXY> keepClear = std::nullopt);
    // M12: a pen `width` tiles east-west and `depth` north-south, laid out the same way. Foliage also skips `avoid` (a
    // water exhibit's pool tiles, which cannot carry scenery).
    PenLayout LayOutPen(
        const TileCoordsXY& min, int32_t width, int32_t depth, const PenSpec& spec, std::optional<TileCoordsXY> keepClear,
        std::span<const TileCoordsXY> avoid = {});
    // M25 (D-3705): the union of `rects` as one pen. One rectangle is LayOutPen itself. Several lay troughs, enrichment
    // and ponds on `rects[0]` as LayOutPen does and spread foliage over the union's free tiles, skipping `keepClear` and
    // `avoid`. The rectangles must be non-empty and the caller keeps the union within a pen's limits; no rectangles give
    // an empty layout.
    PenLayout LayOutShapedPen(
        std::span<const PenRect> rects, const PenSpec& spec, std::optional<TileCoordsXY> keepClear = std::nullopt,
        std::span<const TileCoordsXY> avoid = {});
    // Every edge of a tile in `tiles` whose neighbour across it is not in `tiles`: the walls that fence the union.
    // Row-major by tile, then edge 0..3.
    std::vector<PenEdge> PenBoundaryEdges(std::span<const TileCoordsXY> tiles);
    void PlaceHabitat(ScriptedParkBuilder& builder, const PenLayout& pen, std::string_view surface);
    // Row by row from the middle row, wrapping round the pen. Without `sex` each gets the rarer sex (D-1904).
    void PlaceAnimals(
        ScriptedParkBuilder& builder, const PenLayout& pen, uint32_t first, uint32_t count, std::string_view species,
        std::optional<AnimalSex> sex = std::nullopt);
    /**
     * An M6 pen off an east-west spine path at row `spineY`: fenced, its habitat and animals placed, and the
     * spine-facing panel of its west column a gate (keepers' way in, D-1409). `depth` (M12) makes it `side` wide and
     * `depth` deep, north-south; 0 keeps it square.
     */
    PenLayout BuildSpinePen(
        ScriptedParkBuilder& builder, const TileCoordsXY& min, int32_t side, int32_t spineY, const PenSpec& spec,
        std::string_view fence, int32_t depth = 0);
    // M12: the gate tile of a spine pen `depth` rows deep: the west column's row next to the spine.
    TileCoordsXY SpineGate(const TileCoordsXY& min, int32_t depth, int32_t spineY);
    // M12: BuildSpinePen for a pen already laid out (perhaps with items left out): fence, habitat on `spec.surface`,
    // `spec.animals` animals and the gate.
    void BuildLaidOutSpinePen(
        ScriptedParkBuilder& builder, const PenLayout& pen, int32_t spineY, const PenSpec& spec, std::string_view fence);

    using ScenarioBuildFunc = ScriptedParkResult (*)(GameState_t&, IContext&, const ScenarioOptions&);

    struct ScriptedScenario
    {
        std::string_view name;
        std::string_view description;
        ScenarioOptions defaults;
        ScenarioBuildFunc build;
    };

    // Every named scenario, in listing order.
    std::span<const ScriptedScenario> ScriptedScenarios();
    // nullptr for an unknown name.
    const ScriptedScenario* FindScriptedScenario(std::string_view name);
    // The scenario's own events for these options, in day order. A breach only applies to single-pen parks; for
    // any other park it gives no events.
    std::vector<ScenarioEvent> ScriptedScenarioEvents(const ScriptedScenario& scenario, const ScenarioOptions& options);
} // namespace OpenRCT2::Zoo
