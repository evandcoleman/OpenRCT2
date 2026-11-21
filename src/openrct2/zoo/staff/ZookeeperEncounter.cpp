/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The zookeeper's encounter hosting (M23, D-3309, D-3337). A keeper with nothing to recapture, feed or refill walks to
// the path tile of a kiosk with guests queued and stands at the keeper spot, mid-edge on the fence side between the
// queue's slots, facing the pen (PeepState::hostingEncounter). It records itself as the kiosk's host and stays through
// the kiosk's sessions (step 11 runs them) for at most kMaxSessionsPerStint of them, re-checking its priorities
// between sessions. It leaves, with no move, when the queue empties, the hatch or the pen goes, or something outranks
// hosting; a full stint rests the kiosk for kStintRestTicks so the keeper's lower priorities get a turn.

#include "../../GameState.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Staff.h"
#include "../ZooState.h"
#include "../encounter/EncounterGuestQueue.h"
#include "../encounter/EncounterHost.h"
#include "../encounter/EncounterQueue.h"
#include "../enclosure/EnclosureMapView.h"
#include "ZookeeperBehaviour.h"

#include <algorithm>
#include <cstdlib>
#include <utility>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Held while hosting: the host stands at the spot, not in the middle of the animation loop.
        constexpr uint8_t kWalkingToSpot = 0;
        constexpr uint8_t kAtSpot = 1;

        uint16_t NowStamp(const GameState_t& gameState)
        {
            return static_cast<uint16_t>(gameState.currentTicks);
        }

        const Staff* HostingKeeper(GameState_t& gameState, EntityId id)
        {
            const auto* keeper = gameState.entities.getEntity<Staff>(id);
            if (keeper == nullptr || keeper->assignedStaffType != StaffType::zookeeper)
                return nullptr;
            return keeper->state == PeepState::hostingEncounter ? keeper : nullptr;
        }

        // The pen and kiosk of `key`, when the kiosk is still on a pen that is selling (an eligible animal in it).
        std::optional<KioskAt> OpenKiosk(const ZooState& zoo, const KioskKey& key)
        {
            const auto* kiosk = FindKiosk(zoo, key);
            if (kiosk == nullptr)
                return std::nullopt;
            const auto at = FindKioskAt(zoo, kiosk->pathTile, QueueViewEdge(key));
            if (!at.has_value() || !PenOffer(at->enclosure).has_value())
                return std::nullopt;
            return at;
        }

        void Stand(Staff& keeper, Direction facing)
        {
            keeper.orientation = (facing & 3) << 3;
            keeper.action = PeepActionType::walking;
            keeper.animationFrameNum = 0;
            keeper.animationImageIdOffset = 0;
            keeper.updateCurrentAnimationType();
            keeper.invalidate();
        }
    } // namespace

    std::optional<KioskKey> FindKioskToHost(
        GameState_t& gameState, const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol,
        const std::function<bool(const TileCoordsXYZ&)>& canReach)
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr)
            return std::nullopt;
        struct Candidate
        {
            int32_t distance;
            const KioskKey* key;
            TileCoordsXYZ pathTile;
        };
        std::vector<Candidate> candidates;
        for (const auto& record : zoo->encounters.kiosks)
        {
            if (!IsAwaitingHost(record, NowStamp(gameState)) || HostingKeeper(gameState, record.host) != nullptr)
                continue;
            const auto* kiosk = FindKiosk(*zoo, record.key);
            const TileCoordsXY pathTile = kiosk == nullptr ? TileCoordsXY{} : TileCoordsXY{ kiosk->pathTile.x, kiosk->pathTile.y };
            if (kiosk == nullptr || !inPatrol(pathTile) || !OpenKiosk(*zoo, record.key).has_value())
                continue;
            const auto distance = std::abs(pathTile.x - keeperTile.x) + std::abs(pathTile.y - keeperTile.y);
            candidates.push_back({ distance, &record.key, kiosk->pathTile });
        }
        // Records are in key order, and the sort is stable: ties keep the lowest key.
        std::stable_sort(
            candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
        for (const auto& candidate : candidates)
        {
            if (canReach(candidate.pathTile))
                return *candidate.key;
        }
        return std::nullopt;
    }

    bool IsHostReady(GameState_t& gameState, const KioskRecord& record)
    {
        const auto* keeper = HostingKeeper(gameState, record.host);
        return keeper != nullptr && keeper->subState == kAtSpot && !IsStintFull(record);
    }

    void CountHostedSession(GameState_t& gameState, const KioskKey& key)
    {
        auto& zoo = GetZooState(gameState);
        zoo.encounters = WithSessionCounted(std::move(zoo.encounters), key);
    }

    void ReleaseHost(GameState_t& gameState, const KioskKey& key)
    {
        auto& zoo = GetZooState(gameState);
        const auto* record = FindRecord(zoo.encounters, key);
        if (record == nullptr || record->host.IsNull())
            return;
        const auto host = record->host;
        zoo.encounters = WithHostReleased(std::move(zoo.encounters), key, NowStamp(gameState));
        // Only a keeper still hosting is stood down; one that has moved on (picked up, sent elsewhere) is left alone.
        if (auto* keeper = gameState.entities.getEntity<Staff>(host); keeper != nullptr && keeper->state == PeepState::hostingEncounter)
            keeper->stateReset();
    }

    bool ZookeeperBehaviour::goToKiosk(Staff& keeper, const TileCoordsXYZ& here, const KioskKey& key)
    {
        auto& gameState = getGameState();
        auto& zoo = GetZooState(gameState);
        const auto* kiosk = FindKiosk(zoo, key);
        if (kiosk == nullptr)
            return keeper.doMiscPathFinding();
        if (kiosk->pathTile != here)
            return PenVisit::HeadToward(keeper, here, kiosk->pathTile);

        // Arrived. Another keeper may have taken the kiosk while this one walked.
        const auto* record = FindRecord(zoo.encounters, key);
        if (record == nullptr || !IsAwaitingHost(*record, NowStamp(gameState)) || HostingKeeper(gameState, record->host) != nullptr)
            return keeper.doMiscPathFinding();
        zoo.encounters = WithHost(std::move(zoo.encounters), key, keeper.id);
        const auto edge = QueueViewEdge(key);
        keeper.setState(PeepState::hostingEncounter);
        keeper.subState = kWalkingToSpot;
        keeper.var37 = edge;
        keeper.setDestination(CoordsXY{ keeper.nextLoc } + kFenceSpotOffsets[edge], kFenceSpotTolerance);
        return false;
    }

    bool ZookeeperBehaviour::hasHigherPriorityWork(Staff& keeper)
    {
        const auto& zoo = GetZooState(getGameState());
        const TileCoordsXY here{ keeper.nextLoc };
        const auto inPatrol = [&keeper](const TileCoordsXY& tile) { return keeper.isLocationInPatrol(tile.toCoordsXY()); };
        if (FindEnclosureToFeed(zoo.enclosures, CountAnimalsByEnclosure(), here, inPatrol).has_value())
            return true;
        if (FindGateToRefill(zoo.enclosures, zoo.troughLevels, EnclosureMapView{}, here, inPatrol).has_value())
            return true;
        return findRecaptureJob(keeper).has_value();
    }

    void ZookeeperBehaviour::updateHosting(Staff& keeper)
    {
        keeper.staffMowingTimeout = 0;
        auto& gameState = getGameState();
        const auto& zoo = GetZooState(gameState);
        // A keeper that claims a kiosk the state does not list (a load's sanitise dropped it) is an ordinary keeper.
        const auto* record = FindHostedRecord(zoo.encounters, keeper.id);
        if (record == nullptr)
        {
            keeper.stateReset();
            return;
        }
        const auto key = record->key;
        const auto at = OpenKiosk(zoo, key);
        const bool isBetweenSessions = record->phase == EncounterPhase::idle;
        const bool hasWork = record->queue.empty() || !at.has_value()
            || (isBetweenSessions && (IsStintFull(*record) || hasHigherPriorityWork(keeper)));
        if (hasWork)
        {
            ReleaseHost(gameState, key);
            return;
        }

        const auto edge = QueueViewEdge(key);
        if (keeper.subState == kWalkingToSpot)
        {
            // Walk the few units to the fence side of the tile, then face the pen.
            if (!keeper.checkForPath())
                return;
            const auto [pathingResult, _] = keeper.performNextAction();
            if (!(pathingResult & PATHING_DESTINATION_REACHED))
                return;
            Stand(keeper, edge);
            keeper.subState = kAtSpot;
        }
        // At the spot the keeper holds still: nothing moves it until it leaves.
    }
} // namespace OpenRCT2::Zoo
