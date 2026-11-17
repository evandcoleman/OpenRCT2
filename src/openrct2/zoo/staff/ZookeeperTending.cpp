/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The zookeeper's in-pen task (D-1409): through a gate, to each dung pile, clean it, back out.

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Staff.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../enclosure/EnclosureMapView.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/AnimalRoute.h"
#include "../entity/Dung.h"
#include "../welfare/DungLevel.h"
#include "ZookeeperBehaviour.h"

#include <cstdlib>
#include <limits>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // subState: the step (low 3 bits) and, while cleaning, the animation loops played (bits 3-4).
        enum class TendStep : uint8_t
        {
            entering, // path tile -> first tile inside, through the gate
            walking,  // tile to tile toward the nearest pile, or the gate when done
            cleaning, // the clean-up animation over a pile
            exiting,  // first tile inside -> path tile, through the gate
        };
        constexpr uint8_t kStepMask = 0x07;
        constexpr uint8_t kLoopShift = 3;
        // var37: the gate edge (path tile side, low 2 bits) and piles cleaned this visit (bits 2-7).
        constexpr uint8_t kEdgeMask = 0x03;
        constexpr uint8_t kPilesShift = 2;

        constexpr TileCoordsXY kStep[kNumOrthogonalDirections] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };

        TendStep StepOf(const Staff& keeper)
        {
            return static_cast<TendStep>(keeper.subState & kStepMask);
        }
        uint8_t LoopsOf(const Staff& keeper)
        {
            return keeper.subState >> kLoopShift;
        }
        void SetStep(Staff& keeper, TendStep step, uint8_t loops = 0)
        {
            keeper.subState = static_cast<uint8_t>(EnumValue(step) | (loops << kLoopShift));
        }
        Direction GateEdge(const Staff& keeper)
        {
            return keeper.var37 & kEdgeMask;
        }
        uint8_t PilesCleaned(const Staff& keeper)
        {
            return keeper.var37 >> kPilesShift;
        }
        void SetVisit(Staff& keeper, Direction edge, uint8_t piles)
        {
            keeper.var37 = static_cast<uint8_t>((edge & kEdgeMask) | (piles << kPilesShift));
        }

        TileCoordsXY TileOf(const Staff& keeper)
        {
            return TileCoordsXY{ CoordsXY{ keeper.x, keeper.y } };
        }

        CoordsXY CentreOf(const TileCoordsXY& tile)
        {
            return tile.toCoordsXY().toTileCentre();
        }

        // The keeper's next tile is the surface of the tile (inside a pen) or the path at pathZ.
        void SetNextTile(Staff& keeper, const TileCoordsXY& tile, std::optional<int32_t> pathZ)
        {
            const auto z = pathZ.value_or(TileElementHeight(CentreOf(tile)));
            keeper.nextLoc = { tile.toCoordsXY(), z };
            keeper.setNextFlags(0, false, !pathZ.has_value());
        }

        // Ground height along the gate crossing: from the path's height to the ground inside, in
        // proportion to how far across the 32-unit step the keeper is, so there is no jump.
        int32_t CrossingZ(const CoordsXY& at, const TileCoordsXY& pathTile, int32_t pathZ, const TileCoordsXY& inside)
        {
            const auto from = CentreOf(pathTile);
            const auto across = std::min<int32_t>(std::abs(at.x - from.x) + std::abs(at.y - from.y), kCoordsXYStep);
            const auto insideZ = TileElementHeight(CentreOf(inside));
            return pathZ + (insideZ - pathZ) * across / kCoordsXYStep;
        }

        const Enclosure* PenAt(const TileCoordsXY& tile)
        {
            const auto& zoo = GetZooState(getGameState());
            const auto id = zoo.enclosures.findByTile(tile);
            return id.has_value() ? zoo.enclosures.get(*id) : nullptr;
        }

        // The gate of the pen opening onto the inside tile across the path tile's edge.
        std::optional<ViewEdge> GateOf(const Enclosure& pen, const TileCoordsXY& inside, Direction edge)
        {
            for (const auto& gate : pen.gates)
            {
                const TileCoordsXY pathTile{ gate.pathTile.x, gate.pathTile.y };
                if (gate.edge == edge && pathTile + kStep[edge] == inside)
                    return gate;
            }
            return std::nullopt;
        }

        Dung* DungOn(const TileCoordsXY& tile)
        {
            for (auto* dung : EntityList<Dung>())
                if (TileCoordsXY{ CoordsXY{ dung->x, dung->y } } == tile)
                    return dung;
            return nullptr;
        }

        // Nearest pile in the pen by tile distance (row-major first on a tie).
        std::optional<TileCoordsXY> NearestPile(const Enclosure& pen, const TileCoordsXY& from)
        {
            std::optional<TileCoordsXY> best;
            int32_t bestDistance = std::numeric_limits<int32_t>::max();
            for (const auto* dung : EntityList<Dung>())
            {
                const TileCoordsXY tile{ CoordsXY{ dung->x, dung->y } };
                if (!TileInEnclosure(pen, tile))
                    continue;
                const auto distance = std::abs(tile.x - from.x) + std::abs(tile.y - from.y);
                if (distance < bestDistance || (distance == bestDistance && TileOrder{}(tile, *best)))
                {
                    best = tile;
                    bestDistance = distance;
                }
            }
            return best;
        }

        void PlayCleanAnimation(Staff& keeper)
        {
            keeper.action = PeepActionType::staffWatering;
            keeper.animationFrameNum = 0;
            keeper.animationImageIdOffset = 0;
            keeper.updateCurrentAnimationType();
        }

        // Lost the pen or its gate mid-visit: hand the keeper back to the core's off-path wandering.
        void Abandon(Staff& keeper)
        {
            SetNextTile(keeper, TileOf(keeper), std::nullopt);
            keeper.stateReset();
        }
    } // namespace

    std::optional<ViewEdge> FindGateToClean(
        const EnclosureRegistry& enclosures, std::span<const EnclosureDung> dung, const TileCoordsXY& keeperTile,
        const std::function<bool(const TileCoordsXY&)>& inPatrol)
    {
        std::optional<ViewEdge> best;
        int32_t bestDistance = std::numeric_limits<int32_t>::max();
        for (const auto& pen : enclosures.all())
        {
            if (DungIn(dung, pen.id) == 0)
                continue;
            for (const auto& gate : pen.gates)
            {
                const TileCoordsXY pathTile{ gate.pathTile.x, gate.pathTile.y };
                if (!inPatrol(pathTile))
                    continue;
                const auto distance = std::abs(pathTile.x - keeperTile.x) + std::abs(pathTile.y - keeperTile.y);
                if (distance < bestDistance)
                {
                    best = gate;
                    bestDistance = distance;
                }
            }
        }
        return best;
    }

    void ZookeeperBehaviour::startTending(Staff& keeper, const ViewEdge& gate)
    {
        keeper.setState(PeepState::tendingEnclosure);
        SetStep(keeper, TendStep::entering);
        SetVisit(keeper, gate.edge, 0);
        const TileCoordsXY pathTile{ gate.pathTile.x, gate.pathTile.y };
        keeper.nextLoc = { pathTile.toCoordsXY(), gate.pathTile.z * kCoordsZStep };
        keeper.setDestination(CentreOf(pathTile + kStep[gate.edge]), 0);
    }

    void ZookeeperBehaviour::updateTending(Staff& keeper)
    {
        keeper.staffMowingTimeout = 0;
        const auto edge = GateEdge(keeper);
        switch (StepOf(keeper))
        {
            case TendStep::entering:
            {
                const TileCoordsXY pathTile{ keeper.nextLoc };
                const auto inside = pathTile + kStep[edge];
                if (auto loc = keeper.updateAction(); loc.has_value())
                {
                    keeper.moveTo({ *loc, CrossingZ(*loc, pathTile, keeper.nextLoc.z, inside) });
                    return;
                }
                SetNextTile(keeper, inside, std::nullopt);
                SetStep(keeper, TendStep::walking);
                return;
            }
            case TendStep::walking:
            {
                if (auto loc = keeper.updateAction(); loc.has_value())
                {
                    keeper.moveTo({ *loc, TileElementHeight(*loc) });
                    return;
                }
                const auto here = TileOf(keeper);
                const auto* pen = PenAt(here);
                if (pen == nullptr)
                {
                    Abandon(keeper);
                    return;
                }
                const bool full = PilesCleaned(keeper) >= kMaxPilesPerVisit;
                if (!full && DungOn(here) != nullptr)
                {
                    keeper.orientation = (edge & 3) << 3;
                    PlayCleanAnimation(keeper);
                    SetStep(keeper, TendStep::cleaning, 1);
                    return;
                }
                const auto pile = full ? std::nullopt : NearestPile(*pen, here);
                const auto inside = [&]() {
                    for (const auto& gate : pen->gates)
                        if (gate.edge == edge)
                            return TileCoordsXY{ gate.pathTile.x, gate.pathTile.y } + kStep[edge];
                    return here;
                }();
                const auto goal = pile.value_or(inside);
                if (goal == here)
                {
                    // At the gate with nothing left to do (or no pile reachable): out.
                    const auto gate = GateOf(*pen, here, edge);
                    if (!gate.has_value())
                    {
                        Abandon(keeper);
                        return;
                    }
                    SetStep(keeper, TendStep::exiting);
                    keeper.setDestination(CentreOf({ gate->pathTile.x, gate->pathTile.y }), 0);
                    return;
                }
                const EnclosureMapView map;
                auto direction = NextStepToward(*pen, map, here, goal);
                if (!direction.has_value() && pile.has_value())
                {
                    // That pile can't be reached from here: give up on the rest and leave.
                    SetVisit(keeper, edge, kMaxPilesPerVisit);
                    direction = NextStepToward(*pen, map, here, inside);
                }
                if (!direction.has_value())
                {
                    Abandon(keeper);
                    return;
                }
                const auto next = here + kStep[*direction];
                SetNextTile(keeper, next, std::nullopt);
                keeper.setDestination(CentreOf(next), 0);
                return;
            }
            case TendStep::cleaning:
            {
                if (!keeper.isActionWalking())
                {
                    keeper.updateAction();
                    keeper.invalidate();
                    return;
                }
                if (LoopsOf(keeper) < kCleanAnimationLoops)
                {
                    PlayCleanAnimation(keeper);
                    SetStep(keeper, TendStep::cleaning, LoopsOf(keeper) + 1);
                    return;
                }
                if (auto* dung = DungOn(TileOf(keeper)))
                {
                    dung->remove(getGameState());
                    SetVisit(keeper, edge, PilesCleaned(keeper) + 1);
                }
                SetStep(keeper, TendStep::walking);
                return;
            }
            case TendStep::exiting:
            {
                const auto inside = TileOf(keeper);
                const auto* pen = PenAt(TileCoordsXY{ keeper.nextLoc });
                const auto gate = pen != nullptr ? GateOf(*pen, TileCoordsXY{ keeper.nextLoc }, edge) : std::nullopt;
                if (!gate.has_value())
                {
                    Abandon(keeper);
                    return;
                }
                const TileCoordsXY pathTile{ gate->pathTile.x, gate->pathTile.y };
                const auto pathZ = gate->pathTile.z * kCoordsZStep;
                if (auto loc = keeper.updateAction(); loc.has_value())
                {
                    keeper.moveTo({ *loc, CrossingZ(*loc, pathTile, pathZ, TileCoordsXY{ keeper.nextLoc }) });
                    return;
                }
                (void)inside;
                SetNextTile(keeper, pathTile, pathZ);
                keeper.stateReset();
                return;
            }
        }
    }
} // namespace OpenRCT2::Zoo
