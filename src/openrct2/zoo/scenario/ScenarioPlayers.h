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
#include "../harness/Scenarios.h"
#include "../harness/ZooSim.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/**
 * Building blocks for the starter scenarios' scripted players (D-1711, M12 D-2202): steps, repeating steps, and the
 * restocking every strategy above do-nothing shares. Players act only through game actions and pay for everything.
 */
namespace OpenRCT2::Zoo
{
    PlayerStep Step(std::string name, std::function<void(ScriptedParkBuilder&)> act);
    PlayerStep StepWhen(
        std::string name, std::function<bool(const GameState_t&)> ready, std::function<void(ScriptedParkBuilder&)> act);
    // Plays on every day `ready` holds (PlayerStep::repeats).
    PlayerStep Repeat(
        std::string name, std::function<bool(const GameState_t&)> ready, std::function<void(ScriptedParkBuilder&)> act);

    // A pen a player keeps stocked: one of its tiles (a pen that empties drops out of the registry; its tile still
    // finds it again), its species and how many of them it holds before it is crowded (PenCapacity).
    struct StockedPen
    {
        TileCoordsXY tile;
        std::string species;
        uint32_t capacity{};

        bool operator==(const StockedPen&) const = default;
    };

    // Every enclosure with animals in it now, in registry order, stocked with its first animal's species.
    [[nodiscard]] std::vector<StockedPen> SurveyPens(const GameState_t& gameState);
    // The pen's own animals (housed there now), 0 when it has emptied.
    [[nodiscard]] uint32_t PenHeadcount(const GameState_t& gameState, const TileCoordsXY& tile);
    // What a species costs to buy, or nullopt when it is not loaded.
    [[nodiscard]] std::optional<money64> SpeciesPrice(std::string_view species);
    // Whether the park's cash covers `amount` with `reserve` to spare.
    [[nodiscard]] bool CanAfford(const GameState_t& gameState, money64 amount, money64 reserve = 0);
    // The first pen below capacity whose species the park can buy now, keeping `reserve`; nullopt when none.
    [[nodiscard]] std::optional<StockedPen> PenToRestock(
        const GameState_t& gameState, std::span<const StockedPen> pens, money64 reserve = 0);

    /**
     * M12 (D-2209): the animal a breeder sells from `pen` to give a hen ready to breed room for her largest litter
     * (D-1905). It keeps a breeding pair (the oldest adult male, the oldest hen ready to breed) and every pregnant hen,
     * and picks the youngest of the rest, the latest bought on a tie. nullopt while the pen has room, or when no hen in
     * it is ready to breed with a male there.
     */
    [[nodiscard]] std::optional<EntityId> SurplusAnimal(const GameState_t& gameState, const StockedPen& pen);

    // Buys one animal a day for the first of `pens()` below capacity, while the park can pay and keep `reserve`.
    PlayerStep RestockStep(std::function<std::vector<StockedPen>()> pens, money64 reserve = 0);

    // A rectangular pen site (M31 S7, moved from the starter scenarios): `width` tiles east-west and `depth` north-south
    // from `min`, whose `gate` tile (on its rim) opens across `gateEdge` onto a path.
    struct PenSite
    {
        TileCoordsXY min;
        int32_t width{};
        int32_t depth{};
        TileCoordsXY gate;
        Direction gateEdge{};
    };
    // A site off an east-west spine path at row `spineY`, as the starters' slots are: its gate is the west column's row
    // next to the spine (SpineGate).
    [[nodiscard]] PenSite SpinePenSite(const TileCoordsXY& min, int32_t width, int32_t depth, int32_t spineY);
    // The fence a species' pen has: net for the macaw, steel for the zebra and the tortoise, wood for the rest.
    [[nodiscard]] std::string_view FenceFor(std::string_view species);
    // An aviary (M21, D-3112): the pen netted on every side, a net door at the gate, the macaws' foliage (D-3611) and two
    // perches for the birds, a tall post and a low branch.
    void Aviary(ScriptedParkBuilder& builder, const PenSite& site, const PenSpec& spec);
    // A water exhibit (M21, D-3112): the pen with a glass pane on the gate side, `fence` on the others, and a pool, two
    // steps deep, inside its rim (flooding strips a tile's walls).
    void WaterExhibit(
        ScriptedParkBuilder& builder, const PenSite& site, const PenSpec& spec, std::string_view fence = kWoodFenceObject);
    // A pen fenced with `fence`: fence, habitat on `spec.surface`, `spec.animals` animals, then the gate.
    void FencedPen(ScriptedParkBuilder& builder, const PenSite& site, const PenSpec& spec, std::string_view fence);
    // A full pen for `spec`: a water exhibit for the otter, an aviary for the macaw, a fenced pen for the rest.
    void Pen(ScriptedParkBuilder& builder, const PenSite& site, const PenSpec& spec);

    // What a player keeps in hand for a new 4x6 pen's fence and habitat before starting one (M12, D-2208).
    constexpr money64 kPenBudget = 1000.00_GBP;
    // Whether the park can pay for a new pen and `animals` of `species` to stock it.
    [[nodiscard]] bool CanAffordPen(const GameState_t& gameState, std::string_view species, uint32_t animals);

    // M12 (D-2202): the medium strategy, the same for every scenario. It hires a vet on the first day and keeps the
    // pens it started with stocked to capacity whenever it has the cash; it never builds a pen, never changes
    // research and never fixes habitat.
    ScenarioPlayer MediumPlayer();
} // namespace OpenRCT2::Zoo
