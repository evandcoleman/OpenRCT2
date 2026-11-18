/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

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

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Where on the feed point's path tile the keeper stands, a few units from the fenced
        // edge (same spots the handyman uses to water a neighbouring flower bed).
        constexpr CoordsXY kFeedSpotOffsets[kNumOrthogonalDirections] = {
            { 3, 16 },
            { 16, 29 },
            { 29, 16 },
            { 16, 3 },
        };
        constexpr int32_t kFeedSpotTolerance = 3;
        constexpr int32_t kStepTolerance = 2;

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
        const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol)
    {
        std::optional<EnclosureId> best;
        int32_t bestDistance = std::numeric_limits<int32_t>::max();
        // Enclosures are sorted by id, and only a strictly nearer one replaces the best: ties keep the lowest id.
        for (const auto& enclosure : enclosures.all())
        {
            if (!enclosure.feedPoint.has_value())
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
        if (keeper.state == PeepState::feedingAnimals)
            return true;
        if (keeper.getNextIsSurface())
            return keeper.doMiscPathFinding();

        const auto& zoo = GetZooState(getGameState());
        const auto headcounts = CountAnimalsByEnclosure();
        const auto here = KeeperTile(keeper);
        const auto target = FindEnclosureToFeed(
            zoo.enclosures, headcounts, { here.x, here.y },
            [&keeper](const TileCoordsXY& tile) { return keeper.isLocationInPatrol(tile.toCoordsXY()); });
        if (!target.has_value())
        {
            // Priority: feed > refill > clean (M11, D-2102).
            const auto inPatrol = [&keeper](const TileCoordsXY& tile) {
                return keeper.isLocationInPatrol(tile.toCoordsXY());
            };
            if (const auto refill = FindGateToRefill(zoo.enclosures, zoo.troughLevels, { here.x, here.y }, inPatrol))
                return goInBy(keeper, here, *refill, PenVisit::TaskKind::refill);
            const auto dung = CountDungByEnclosure(zoo.enclosures);
            const auto gate = FindGateToClean(zoo.enclosures, dung, { here.x, here.y }, inPatrol);
            if (!gate.has_value())
                return keeper.doMiscPathFinding();
            return goInBy(keeper, here, *gate, PenVisit::TaskKind::clean);
        }

        const auto& feedPoint = *zoo.enclosures.get(*target)->feedPoint;
        if (feedPoint.pathTile == here)
        {
            startFeeding(keeper, feedPoint.edge);
            return false;
        }
        return headToward(keeper, here, feedPoint.pathTile);
    }

    bool ZookeeperBehaviour::goInBy(Staff& keeper, const TileCoordsXYZ& here, const ViewEdge& gate, PenVisit::TaskKind kind)
    {
        if (gate.pathTile != here)
            return headToward(keeper, here, gate.pathTile);
        PenVisit::Start(keeper, gate, kind);
        return false;
    }

    bool ZookeeperBehaviour::headToward(Staff& keeper, const TileCoordsXYZ& here, const TileCoordsXYZ& goal)
    {
        const auto direction = PathFinding::ChooseDirection(here, goal, keeper, false, RideId::GetNull());
        if (direction == kInvalidDirection)
        {
            // No route (path edited, or the goal is on another level): wander and retry from the next tile.
            keeper.resetPathfindGoal();
            return keeper.doMiscPathFinding();
        }
        keeper.peepDirection = direction;
        const auto nextTileCentre = CoordsXY{ keeper.nextLoc } + CoordsDirectionDelta[direction] + CoordsXY{ 16, 16 };
        keeper.setDestination(nextTileCentre, kStepTolerance);
        return false;
    }

    void ZookeeperBehaviour::startFeeding(Staff& keeper, Direction edge)
    {
        keeper.setState(PeepState::feedingAnimals);
        keeper.subState = 0;
        keeper.var37 = edge;
        keeper.setDestination(CoordsXY{ keeper.nextLoc } + kFeedSpotOffsets[edge], kFeedSpotTolerance);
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
