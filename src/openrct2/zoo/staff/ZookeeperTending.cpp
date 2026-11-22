/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The zookeeper's in-pen cleaning (D-1409): through a gate, to each dung pile, clean it, back out. The walking is
// PenVisit's (D-2102); this file says where the piles are and what cleaning one does.

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Staff.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureMapView.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/AnimalRoute.h"
#include "../entity/Dung.h"
#include "../welfare/DungLevel.h"
#include "PenVisit.h"
#include "ZookeeperBehaviour.h"
#include "ZookeeperTasks.h"

#include <cstdlib>
#include <limits>

namespace OpenRCT2::Zoo
{
    namespace
    {
        Dung* DungOn(const TileCoordsXY& tile)
        {
            for (auto* dung : EntityList<Dung>())
                if (TileCoordsXY{ CoordsXY{ dung->x, dung->y } } == tile)
                    return dung;
            return nullptr;
        }

        // Nearest pile in the pen by tile distance (row-major first on a tie), among those a keeper can walk to: a pile the
        // water walls off must not hide the reachable ones behind it.
        std::optional<TileCoordsXY> NearestPile(const Enclosure& pen, const TileCoordsXY& from)
        {
            std::optional<TileCoordsXY> best;
            int32_t bestDistance = std::numeric_limits<int32_t>::max();
            const auto walkable = KeeperWalkableTiles(pen, EnclosureMapView{});
            for (const auto* dung : EntityList<Dung>())
            {
                const TileCoordsXY tile{ CoordsXY{ dung->x, dung->y } };
                if (!TileInEnclosure(pen, tile) || IsOffLimitsToStaff(tile)
                    || !std::binary_search(walkable.begin(), walkable.end(), tile, TileOrder{}))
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

        // The visit's counter is the piles cleaned so far; at kMaxPilesPerVisit the keeper heads out.
        bool VisitFull(const Staff& keeper)
        {
            return PenVisit::Counter(keeper) >= kMaxPilesPerVisit;
        }

        PenVisit::Task MakeCleanTask()
        {
            return PenVisit::Task{
                .workAction = PeepActionType::staffWatering,
                .workLoops = kCleanAnimationLoops,
                .workHere = [](Staff& keeper, const Enclosure&, const TileCoordsXY& here) -> std::optional<Direction> {
                    if (!VisitFull(keeper) && DungOn(here) != nullptr)
                        return PenVisit::GateEdge(keeper);
                    return std::nullopt;
                },
                .goal = [](Staff& keeper, const Enclosure& pen, const TileCoordsXY& here) -> std::optional<TileCoordsXY> {
                    return VisitFull(keeper) ? std::nullopt : NearestPile(pen, here);
                },
                .giveUp = [](Staff& keeper) { PenVisit::SetCounter(keeper, kMaxPilesPerVisit); },
                .finishWork =
                    [](Staff& keeper, const TileCoordsXY& here) {
                        if (auto* dung = DungOn(here))
                        {
                            dung->remove(getGameState());
                            PenVisit::SetCounter(keeper, PenVisit::Counter(keeper) + 1);
                        }
                    },
            };
        }
    } // namespace

    std::vector<TileCoordsXY> KeeperWalkableTiles(const Enclosure& pen, const IEnclosureMapView& map)
    {
        std::vector<TileCoordsXY> starts;
        for (const auto& gate : pen.gates)
            if (!PenVisit::GateOpensOnWater(gate, map))
                starts.push_back(PenVisit::InsideOf(gate));
        return ReachableTiles(pen, map, starts, WaterAccess::dry);
    }

    std::vector<EnclosureDung> CountDungKeepersCanReach(const EnclosureRegistry& enclosures)
    {
        const auto all = CountDungByEnclosure(enclosures);
        const EnclosureMapView map;
        std::vector<EnclosureDung> reachable;
        for (const auto& counted : all)
        {
            const auto* pen = enclosures.get(counted.enclosure);
            if (pen == nullptr)
                continue;
            const auto walkable = KeeperWalkableTiles(*pen, map);
            uint16_t piles = 0;
            for (const auto* dung : EntityList<Dung>())
            {
                const TileCoordsXY tile{ CoordsXY{ dung->x, dung->y } };
                if (!IsOffLimitsToStaff(tile) && std::binary_search(walkable.begin(), walkable.end(), tile, TileOrder{}))
                    piles++;
            }
            if (piles > 0)
                reachable.push_back({ counted.enclosure, piles });
        }
        return reachable;
    }

    std::optional<ViewEdge> FindGateToClean(
        const EnclosureRegistry& enclosures, std::span<const EnclosureDung> dung, const TileCoordsXY& keeperTile,
        const std::function<bool(const TileCoordsXY&)>& inPatrol, const PenOpen& isOpen)
    {
        std::optional<ViewEdge> best;
        int32_t bestDistance = std::numeric_limits<int32_t>::max();
        for (const auto& pen : enclosures.all())
        {
            if (DungIn(dung, pen.id) == 0 || (isOpen && !isOpen(pen.id)))
                continue;
            for (const auto& gate : pen.gates)
            {
                const TileCoordsXY pathTile{ gate.pathTile.x, gate.pathTile.y };
                if (!inPatrol(pathTile) || PenVisit::GateOpensOnWater(gate))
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

    const PenVisit::Task& CleanTask()
    {
        static const PenVisit::Task kClean = MakeCleanTask();
        return kClean;
    }

    void ZookeeperBehaviour::updateTending(Staff& keeper)
    {
        // A kind a keeper never starts (a corrupt save) walks the cleaning task, which only ever leaves the pen.
        switch (PenVisit::KindOf(keeper))
        {
            case PenVisit::TaskKind::refill:
                PenVisit::Update(keeper, RefillTask());
                break;
            case PenVisit::TaskKind::recapture:
                PenVisit::Update(keeper, RecaptureTask());
                break;
            default:
                PenVisit::Update(keeper, CleanTask());
                break;
        }
    }
} // namespace OpenRCT2::Zoo
