/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../enclosure/EnclosureMapView.h"
#include "ZookeeperBehaviour.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../management/Finance.h"
#include "../../object/ObjectManager.h"
#include "../../entity/Staff.h"
#include "../../peep/GuestPathfinding.h"
#include "../../util/Util.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/Animal.h"
#include "../welfare/DungLevel.h"
#include "KeeperClaims.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace OpenRCT2::Zoo
{
    namespace
    {
        uint16_t AnimalsIn(std::span<const EnclosureHeadcount> headcounts, EnclosureId id)
        {
            const auto it = std::find_if(
                headcounts.begin(), headcounts.end(), [id](const EnclosureHeadcount& h) { return h.enclosure == id; });
            return it == headcounts.end() ? 0 : it->animals;
        }

        // What `rationsPerAnimal` rations for every animal in the enclosure cost, at each species' price.
        money64 FeedCost(EnclosureId enclosure, uint16_t rationsPerAnimal)
        {
            auto& objects = GetContext()->GetObjectManager();
            money64 cost = 0;
            for (const auto* animal : EntityList<Animal>())
            {
                if (animal->enclosure != enclosure)
                    continue;
                if (const auto* species = objects.GetLoadedObject<AnimalObject>(animal->speciesIndex))
                    cost += species->getSpecies().feedCostPerRation * rationsPerAnimal;
            }
            return cost;
        }

        TileCoordsXYZ KeeperTile(const Staff& keeper)
        {
            return TileCoordsXYZ{ keeper.nextLoc };
        }

        void PlayFeedAnimation(Staff& keeper)
        {
            keeper.action = PeepActionType::staffWatering;
            keeper.animationFrameNum = 0;
            keeper.animationImageIdOffset = 0;
            keeper.updateCurrentAnimationType();
        }
    } // namespace

    std::optional<EnclosureId> FindEnclosureToFeed(
        const EnclosureRegistry& enclosures, std::span<const EnclosureHeadcount> headcounts,
        const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol, const PenOpen& isOpen)
    {
        std::optional<EnclosureId> best;
        int32_t bestDistance = std::numeric_limits<int32_t>::max();
        // Enclosures are sorted by id, and only a strictly nearer one replaces the best: ties keep the lowest id.
        for (const auto& enclosure : enclosures.all())
        {
            if (!enclosure.feedPoint.has_value() || (isOpen && !isOpen(enclosure.id)))
                continue;
            const auto animals = AnimalsIn(headcounts, enclosure.id);
            if (animals == 0 || enclosure.foodStock >= animals)
                continue;
            const TileCoordsXY feedTile{ enclosure.feedPoint->pathTile.x, enclosure.feedPoint->pathTile.y };
            if (!inPatrol(feedTile))
                continue;
            const auto distance = std::abs(feedTile.x - keeperTile.x) + std::abs(feedTile.y - keeperTile.y);
            if (distance < bestDistance)
            {
                best = enclosure.id;
                bestDistance = distance;
            }
        }
        return best;
    }

    bool ZookeeperBehaviour::doPathFinding(Staff& keeper)
    {
        // At the feed spot the feeding update owns the keeper; don't pick a new destination.
        if (keeper.state == PeepState::feedingAnimals || keeper.state == PeepState::servicingTanks)
            return true;
        if (keeper.getNextIsSurface())
        {
            // Off the path inside a fence ring (dropped into a pen, D-3520): walk out by the gate first.
            if (PenVisit::EscapeIfWalledIn(keeper, PenVisit::TaskKind::clean))
                return false;
            return keeper.doMiscPathFinding();
        }
        // Priority: recapture > feed > refill > host > tanks > clean (M11, D-2107; M23, D-3309; M24, D-3409).
        if (tryStartRecapture(keeper))
            return false;

        const auto& zoo = GetZooState(getGameState());
        const auto headcounts = CountAnimalsByEnclosure();
        const auto here = KeeperTile(keeper);
        // What the other keepers already do (D-3521): a pen is skipped once it has all the keepers its work needs.
        const auto claims = KeeperClaims::Of(keeper, zoo.enclosures);
        const auto dung = CountDungKeepersCanReach(zoo.enclosures);
        const EnclosureMapView map;
        const auto needsAnother = [&](EnclosureId id) {
            const auto* pen = zoo.enclosures.get(id);
            return pen != nullptr
                && claims.visitsTo(id) < PenWorkVisits(*pen, dung, LowTroughsKeepersCanReach(*pen, map, zoo.troughLevels));
        };
        const auto target = FindEnclosureToFeed(
            zoo.enclosures, headcounts, { here.x, here.y },
            [&keeper](const TileCoordsXY& tile) { return keeper.isLocationInPatrol(tile.toCoordsXY()); },
            [&claims](EnclosureId id) { return !claims.isFeeding(id); });
        if (!target.has_value())
        {
            // Then refill, then clean (M11, D-2102).
            const auto inPatrol = [&keeper](const TileCoordsXY& tile) {
                return keeper.isLocationInPatrol(tile.toCoordsXY());
            };
            if (const auto refill = FindGateToRefill(
                    zoo.enclosures, zoo.troughLevels, map, { here.x, here.y }, inPatrol, needsAnother))
                return PenVisit::GoInBy(keeper, here, *refill, PenVisit::TaskKind::refill);
            // Then host an encounter kiosk with guests queued (M23, D-3309), ahead of cleaning.
            const auto canReach = [&keeper](const TileCoordsXYZ& goal) {
                // Standing on the kiosk's tile already is as reachable as it gets (ChooseDirection has no way to go).
                return goal == KeeperTile(keeper)
                    || PathFinding::ChooseDirection(KeeperTile(keeper), goal, keeper, false, RideId::GetNull())
                    != kInvalidDirection;
            };
            if (const auto kiosk = FindKioskToHost(getGameState(), { here.x, here.y }, inPatrol, canReach))
                return goToKiosk(keeper, here, *kiosk);
            // Then an aquarium's tanks (M24, D-3409), ahead of cleaning.
            if (const auto aquarium = FindAquariumToService(
                    getGameState(), { here.x, here.y }, inPatrol, canReach,
                    [&claims](const TileCoordsXYZ& door) { return claims.isHeadingTo(door); }))
                return goToAquarium(keeper, here, *aquarium);
            const auto gate = FindGateToClean(zoo.enclosures, dung, { here.x, here.y }, inPatrol, needsAnother);
            if (!gate.has_value())
                return keeper.doMiscPathFinding();
            return PenVisit::GoInBy(keeper, here, *gate, PenVisit::TaskKind::clean);
        }

        const auto& feedPoint = *zoo.enclosures.get(*target)->feedPoint;
        if (feedPoint.pathTile == here)
        {
            startFeeding(keeper, feedPoint.edge);
            return false;
        }
        return PenVisit::HeadToward(keeper, here, feedPoint.pathTile);
    }

    void ZookeeperBehaviour::startFeeding(Staff& keeper, Direction edge)
    {
        keeper.setState(PeepState::feedingAnimals);
        keeper.subState = 0;
        keeper.var37 = edge;
        keeper.setDestination(CoordsXY{ keeper.nextLoc } + kFenceSpotOffsets[edge], kFenceSpotTolerance);
    }

    void ZookeeperBehaviour::updateFeeding(Staff& keeper)
    {
        keeper.staffMowingTimeout = 0;
        if (keeper.subState == 0)
        {
            // Walk the few units to the fence side of the tile, then face the fence.
            if (!keeper.checkForPath())
                return;
            const auto [pathingResult, _] = keeper.performNextAction();
            if (!(pathingResult & PATHING_DESTINATION_REACHED))
                return;
            keeper.orientation = (keeper.var37 & 3) << 3;
            PlayFeedAnimation(keeper);
            keeper.subState = 1;
            return;
        }

        if (!keeper.isActionWalking())
        {
            keeper.updateAction();
            keeper.invalidate();
            return;
        }
        if (keeper.subState < kFeedAnimationLoops)
        {
            keeper.subState++;
            PlayFeedAnimation(keeper);
            return;
        }

        deliverFood(keeper);
        keeper.stateReset();
    }

    void ZookeeperBehaviour::deliverFood(Staff& keeper)
    {
        // Re-resolve from where the keeper stands: a fence or enclosure changed mid-feed gets nothing.
        auto& zoo = GetZooState(getGameState());
        const ViewEdge spot{ KeeperTile(keeper), static_cast<Direction>(keeper.var37 & 3) };
        const auto& enclosures = zoo.enclosures.all();
        const auto it = std::find_if(
            enclosures.begin(), enclosures.end(), [&spot](const Enclosure& e) { return e.feedPoint == spot; });
        if (it == enclosures.end())
            return;

        const auto headcounts = CountAnimalsByEnclosure();
        const uint32_t rations = uint32_t{ kRationsPerAnimal } * AnimalsIn(headcounts, it->id);
        if (rations == 0)
            return;
        const auto capped = std::min<uint32_t>(rations, std::numeric_limits<uint16_t>::max());
        zoo.enclosures.addFood(it->id, static_cast<uint16_t>(capped));
        // The food is bought as it is delivered (D-1004): a running cost, like wages.
        const auto& gameState = getGameState();
        if (const auto cost = FeedCost(it->id, kRationsPerAnimal); cost > 0 && !gameState.park.flags.has(ParkFlag::noMoney))
            FinancePayment(cost, ExpenditureType::animalFeed);
        keeper.staffAnimalsFed = AddClamp(keeper.staffAnimalsFed, 1u);
        keeper.windowInvalidateFlags |= PEEP_INVALIDATE_STAFF_STATS;
    }
} // namespace OpenRCT2::Zoo
