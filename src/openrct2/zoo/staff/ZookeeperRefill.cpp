/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The zookeeper's trough refilling (M11, D-2102): through a gate, to where an animal drinks from each trough below
// half, face it, fill it to the brim, back out. Free (D-2106). The walking is PenVisit's.

#include "../../GameState.h"
#include "../../entity/Staff.h"
#include "../ZooState.h"
#include "../care/WaterSupply.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureMapView.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../welfare/Habitat.h"
#include "ZookeeperBehaviour.h"
#include "ZookeeperTasks.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        bool NeedsRefill(const TroughLevel& trough)
        {
            return trough.level < kRefillBelowDrinks;
        }

        bool InPen(const Enclosure& pen, const TroughLevel& trough)
        {
            return NeedsRefill(trough) && TileInEnclosure(pen, trough.tile);
        }

        bool HasLowTrough(const Enclosure& pen, std::span<const TroughLevel> troughs, const IEnclosureMapView& map)
        {
            // Cheap test first: the reachability walk only runs for a pen that has a low trough at all.
            return std::any_of(troughs.begin(), troughs.end(), [&pen](const TroughLevel& t) { return InPen(pen, t); })
                && !LowTroughsKeepersCanReach(pen, map, troughs).empty();
        }

        // A low trough of the pen, the tile a keeper refills it from and the facing toward it.
        struct RefillSpot
        {
            TroughLevel trough;
            TileCoordsXY stand;
            Direction facing{};
        };

        // The pen's troughs below half, in trough order, each with the spot an animal would drink from.
        std::vector<RefillSpot> LowTroughs(const Enclosure& pen)
        {
            const auto& zoo = GetZooState(getGameState());
            const EnclosureMapView map;
            std::vector<RefillSpot> spots;
            for (const auto& trough : LowTroughsKeepersCanReach(pen, map, zoo.troughLevels))
            {
                const auto point = TroughDrinkPoint(pen, map, trough.tile, trough.baseZ);
                spots.push_back({ trough, TileCoordsXY{ point.spot }, point.facing });
            }
            return spots;
        }

        bool VisitFull(const Staff& keeper)
        {
            return PenVisit::Counter(keeper) >= kMaxTroughsPerVisit;
        }

        std::optional<Direction> RefillHere(Staff& keeper, const Enclosure& pen, const TileCoordsXY& here)
        {
            if (VisitFull(keeper))
                return std::nullopt;
            for (const auto& spot : LowTroughs(pen))
                if (spot.stand == here)
                    return spot.facing;
            return std::nullopt;
        }

        // The nearest refill spot by tile distance (row-major first on a tie).
        std::optional<TileCoordsXY> NearestSpot(Staff& keeper, const Enclosure& pen, const TileCoordsXY& here)
        {
            if (VisitFull(keeper))
                return std::nullopt;
            std::optional<TileCoordsXY> best;
            int32_t bestDistance = std::numeric_limits<int32_t>::max();
            for (const auto& spot : LowTroughs(pen))
            {
                const auto distance = std::abs(spot.stand.x - here.x) + std::abs(spot.stand.y - here.y);
                if (distance < bestDistance || (distance == bestDistance && TileOrder{}(spot.stand, *best)))
                {
                    best = spot.stand;
                    bestDistance = distance;
                }
            }
            return best;
        }

        // Fills every low trough refilled from `here`; a pen gone mid-animation gets nothing.
        void Refill(Staff& keeper, const TileCoordsXY& here)
        {
            const auto* pen = PenVisit::PenAt(here);
            if (pen == nullptr)
                return;
            const auto spots = LowTroughs(*pen);
            auto& zoo = GetZooState(getGameState());
            TroughWater water(zoo.troughLevels);
            bool any = false;
            for (const auto& spot : spots)
                if (spot.stand == here)
                    any = water.refill(spot.trough.tile, spot.trough.baseZ) || any;
            zoo.habitatsDirty = zoo.habitatsDirty || water.wetnessChanged();
            if (any)
                PenVisit::SetCounter(keeper, PenVisit::Counter(keeper) + 1);
        }

        PenVisit::Task MakeRefillTask()
        {
            return PenVisit::Task{
                .workAction = PeepActionType::staffWatering,
                .workLoops = kRefillAnimationLoops,
                .workHere = RefillHere,
                .goal = NearestSpot,
                .giveUp = [](Staff& keeper) { PenVisit::SetCounter(keeper, kMaxTroughsPerVisit); },
                .finishWork = Refill,
            };
        }
    } // namespace

    std::vector<TroughLevel> LowTroughsKeepersCanReach(
        const Enclosure& pen, const IEnclosureMapView& map, std::span<const TroughLevel> troughs)
    {
        std::vector<TroughLevel> low;
        std::copy_if(troughs.begin(), troughs.end(), std::back_inserter(low), [&pen](const TroughLevel& t) {
            return InPen(pen, t);
        });
        if (low.empty())
            return low;
        const auto walkable = KeeperWalkableTiles(pen, map);
        std::erase_if(low, [&](const TroughLevel& trough) {
            const TileCoordsXY stand{ TroughDrinkPoint(pen, map, trough.tile, trough.baseZ).spot };
            return !std::binary_search(walkable.begin(), walkable.end(), stand, TileOrder{});
        });
        return low;
    }

    std::optional<ViewEdge> FindGateToRefill(
        const EnclosureRegistry& enclosures, std::span<const TroughLevel> troughs, const IEnclosureMapView& map,
        const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol, const PenOpen& isOpen)
    {
        std::optional<ViewEdge> best;
        int32_t bestDistance = std::numeric_limits<int32_t>::max();
        for (const auto& pen : enclosures.all())
        {
            if (!HasLowTrough(pen, troughs, map) || (isOpen && !isOpen(pen.id)))
                continue;
            for (const auto& gate : pen.gates)
            {
                const TileCoordsXY pathTile{ gate.pathTile.x, gate.pathTile.y };
                if (!inPatrol(pathTile) || PenVisit::GateOpensOnWater(gate, map))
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

    const PenVisit::Task& RefillTask()
    {
        static const PenVisit::Task kRefill = MakeRefillTask();
        return kRefill;
    }
} // namespace OpenRCT2::Zoo
