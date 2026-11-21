/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "KeeperClaims.h"

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Staff.h"
#include "../ZooState.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../welfare/DungLevel.h"
#include "PenVisit.h"
#include "ZookeeperBehaviour.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr uint32_t CeilDiv(uint32_t n, uint32_t d)
        {
            return (n + d - 1) / d;
        }

        bool IsLowTroughIn(const TroughLevel& trough, const Enclosure& pen)
        {
            return trough.level < kRefillBelowDrinks && TileInEnclosure(pen, trough.tile);
        }

        bool HasGateAt(const Enclosure& pen, const TileCoordsXYZD& goal)
        {
            return std::ranges::any_of(pen.gates, [&goal](const ViewEdge& gate) {
                return gate.pathTile.x == goal.x && gate.pathTile.y == goal.y && gate.pathTile.z == goal.z;
            });
        }

        // The pen a tending keeper is cleaning or refilling, from the gate it will leave by; none once it is leaving.
        std::optional<EnclosureId> PenBeingTended(const Staff& keeper)
        {
            const auto kind = PenVisit::KindOf(keeper);
            if (kind != PenVisit::TaskKind::clean && kind != PenVisit::TaskKind::refill)
                return std::nullopt;
            const auto step = PenVisit::StepOf(keeper);
            if (step != PenVisit::Step::entering && step != PenVisit::Step::walking && step != PenVisit::Step::working)
                return std::nullopt;
            const auto gate = PenVisit::ExitGate(keeper);
            if (!gate.has_value())
                return std::nullopt;
            const auto* pen = PenVisit::PenAt(PenVisit::InsideOf(*gate));
            return pen == nullptr ? std::nullopt : std::optional<EnclosureId>(pen->id);
        }
    } // namespace

    KeeperClaims KeeperClaims::Of(const Staff& self, const EnclosureRegistry& enclosures)
    {
        KeeperClaims claims;
        for (const auto* other : EntityList<Staff>())
        {
            if (other == &self || other->assignedStaffType != StaffType::zookeeper)
                continue;
            switch (other->state)
            {
                case PeepState::tendingEnclosure:
                    if (const auto pen = PenBeingTended(*other))
                        claims._visits.push_back(*pen);
                    break;
                case PeepState::feedingAnimals:
                    for (const auto& pen : enclosures.all())
                        if (pen.feedPoint.has_value() && pen.feedPoint->pathTile == TileCoordsXYZ{ other->nextLoc })
                            claims._feeds.push_back(pen.id);
                    break;
                case PeepState::patrolling:
                {
                    const auto& goal = other->pathfindGoal;
                    if (goal.isNull())
                        break;
                    claims._goals.push_back({ goal.x, goal.y, goal.z });
                    for (const auto& pen : enclosures.all())
                    {
                        if (HasGateAt(pen, goal))
                            claims._visits.push_back(pen.id);
                        if (pen.feedPoint.has_value() && pen.feedPoint->pathTile == TileCoordsXYZ{ goal.x, goal.y, goal.z })
                            claims._feeds.push_back(pen.id);
                    }
                    break;
                }
                default:
                    break;
            }
        }
        return claims;
    }

    uint32_t KeeperClaims::visitsTo(EnclosureId pen) const
    {
        return static_cast<uint32_t>(std::ranges::count(_visits, pen));
    }

    bool KeeperClaims::isHeadingTo(const TileCoordsXYZ& pathTile) const
    {
        return std::ranges::find(_goals, pathTile) != _goals.end();
    }

    bool KeeperClaims::isFeeding(EnclosureId pen) const
    {
        return std::ranges::find(_feeds, pen) != _feeds.end();
    }

    uint32_t PenWorkVisits(const Enclosure& pen, std::span<const EnclosureDung> dung, std::span<const TroughLevel> troughs)
    {
        const auto lowTroughs = static_cast<uint32_t>(
            std::ranges::count_if(troughs, [&pen](const TroughLevel& trough) { return IsLowTroughIn(trough, pen); }));
        return CeilDiv(DungIn(dung, pen.id), kMaxPilesPerVisit) + CeilDiv(lowTroughs, kMaxTroughsPerVisit);
    }
} // namespace OpenRCT2::Zoo
