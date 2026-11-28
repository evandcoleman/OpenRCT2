/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 (D-3409): a zookeeper servicing an aquarium's tanks. It goes in at the path tile before the entrance and is hidden,
// like a riding guest, until it comes out on the same spot.

#include "../../GameState.h"
#include "../../entity/Staff.h"
#include "../../management/Finance.h"
#include "../../ride/Ride.h"
#include "../ZooState.h"
#include "../aquarium/AquariumCare.h"
#include "../aquarium/AquariumRide.h"
#include "ZookeeperBehaviour.h"

#include <algorithm>
#include <cstdlib>
#include <tuple>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr uint8_t kWalkingIn = 0;
        constexpr uint8_t kInside = 1;
        // Where the keeper goes in and comes out, by the entrance's edge of the path tile: the fence spots (D-1405)
        // moved onto the walking grid. Walking is 2 units a step from a tile centre, and stepping through a pen gate
        // needs an exact arrival, so a keeper put out on an odd spot could never reach one (D-3438).
        constexpr CoordsXY kDoorSpotOffsets[kNumOrthogonalDirections] = {
            { 4, 16 },
            { 16, 28 },
            { 28, 16 },
            { 16, 4 },
        };

        const AquariumRecord* RecordServicedBy(const AquariumState& state, EntityId keeper)
        {
            const auto it = std::ranges::find(state.aquariums, keeper, &AquariumRecord::serviceKeeper);
            return it == state.aquariums.end() ? nullptr : &*it;
        }

        // The spot on the path tile by the entrance where the keeper goes in and comes out.
        CoordsXYZ DoorSpot(const Staff& keeper)
        {
            const auto spot = CoordsXY{ keeper.nextLoc } + kDoorSpotOffsets[keeper.var37 & 3];
            return { spot, keeper.nextLoc.z };
        }

        // Back on the path where it went in, as an ordinary keeper.
        void ComeOut(Staff& keeper)
        {
            keeper.moveTo(DoorSpot(keeper));
            keeper.stateReset();
        }

        void PayForService(GameState_t& gameState, DisplayKind kind)
        {
            if (!gameState.park.flags.has(ParkFlag::noMoney))
                FinancePayment(GetTankSpec(kind).serviceCost, ExpenditureType::animalFeed);
        }

        // Every tank in need whose kServiceTicksPerTank has run since `record.serviceTick`, in tank order.
        AquariumRecord ServiceDueTanks(GameState_t& gameState, AquariumRecord record)
        {
            while (gameState.currentTicks - record.serviceTick >= kServiceTicksPerTank)
            {
                const auto tank = std::ranges::find_if(record.tanks, NeedsService);
                if (tank == record.tanks.end())
                    break;
                PayForService(gameState, tank->kind);
                *tank = Serviced(*tank);
                record.serviceTick += kServiceTicksPerTank;
            }
            return record;
        }
    } // namespace

    std::optional<RideId> FindAquariumToService(
        GameState_t& gameState, const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol,
        const std::function<bool(const TileCoordsXYZ&)>& canReach, const std::function<bool(const TileCoordsXYZ&)>& isClaimed)
    {
        struct Candidate
        {
            int32_t distance;
            RideId ride;
            TileCoordsXYZ pathTile;
        };
        std::vector<Candidate> candidates;
        for (const auto& record : GetZooState(gameState).aquariums.aquariums)
        {
            if (!AnyTankNeedsService(record) || IsServicingKeeper(gameState, record.serviceKeeper))
                continue;
            const auto* ride = GetAquarium(record.ride);
            const auto door = ride == nullptr ? std::nullopt : AquariumServiceDoor(*ride);
            if (!door.has_value() || !inPatrol({ door->pathTile.x, door->pathTile.y })
                || (isClaimed && isClaimed(door->pathTile)))
                continue;
            const auto distance = std::abs(door->pathTile.x - keeperTile.x) + std::abs(door->pathTile.y - keeperTile.y);
            candidates.push_back({ distance, record.ride, door->pathTile });
        }
        std::ranges::sort(candidates, {}, [](const Candidate& c) { return std::tuple(c.distance, c.ride); });
        const auto reachable = std::ranges::find_if(candidates, [&canReach](const Candidate& c) { return canReach(c.pathTile); });
        return reachable == candidates.end() ? std::nullopt : std::optional(reachable->ride);
    }

    bool ZookeeperBehaviour::goToAquarium(Staff& keeper, const TileCoordsXYZ& here, RideId rideId)
    {
        auto& gameState = getGameState();
        const auto* ride = GetAquarium(rideId);
        const auto door = ride == nullptr ? std::nullopt : AquariumServiceDoor(*ride);
        if (!door.has_value())
            return keeper.doMiscPathFinding();
        if (door->pathTile != here)
            return PenVisit::HeadToward(keeper, here, door->pathTile);

        // Arrived. Another keeper may have gone in, or the tanks been serviced, while this one walked.
        auto& zoo = GetZooState(gameState);
        const auto* record = zoo.aquariums.find(rideId);
        if (record == nullptr || !AnyTankNeedsService(*record) || IsServicingKeeper(gameState, record->serviceKeeper))
            return keeper.doMiscPathFinding();
        auto claimed = *record;
        claimed.serviceKeeper = keeper.id;
        zoo.aquariums = WithRecord(std::move(zoo.aquariums), std::move(claimed));
        keeper.setState(PeepState::servicingTanks);
        keeper.subState = kWalkingIn;
        keeper.var37 = door->edge;
        keeper.setDestination(CoordsXY{ keeper.nextLoc } + kDoorSpotOffsets[door->edge], kFenceSpotTolerance);
        return false;
    }

    void ZookeeperBehaviour::updateServicing(Staff& keeper)
    {
        keeper.staffMowingTimeout = 0;
        auto& gameState = getGameState();
        auto& zoo = GetZooState(gameState);
        // A keeper no record lists (the aquarium was demolished, or a load's sanitise released it) comes straight out.
        const auto* listed = RecordServicedBy(zoo.aquariums, keeper.id);
        if (listed == nullptr)
        {
            if (keeper.x == kLocationNull)
                ComeOut(keeper);
            else
                keeper.stateReset();
            return;
        }
        auto record = *listed;

        if (keeper.subState == kWalkingIn)
        {
            if (!keeper.checkForPath())
                return;
            const auto [pathingResult, _] = keeper.performNextAction();
            if (!(pathingResult & PATHING_DESTINATION_REACHED))
                return;
            if (!AnyTankNeedsService(record))
            {
                // Nothing left to do: it never goes in, so it never blinks out and back.
                record.serviceKeeper = EntityId::GetNull();
                zoo.aquariums = WithRecord(std::move(zoo.aquariums), std::move(record));
                keeper.stateReset();
                return;
            }
            keeper.invalidate();
            keeper.moveTo({ kLocationNull, 0, 0 });
            keeper.subState = kInside;
            record.serviceTick = gameState.currentTicks;
            zoo.aquariums = WithRecord(std::move(zoo.aquariums), std::move(record));
            return;
        }

        record = ServiceDueTanks(gameState, std::move(record));
        const bool isDone = !AnyTankNeedsService(record);
        if (isDone)
            record.serviceKeeper = EntityId::GetNull();
        zoo.aquariums = WithRecord(std::move(zoo.aquariums), std::move(record));
        if (isDone)
            ComeOut(keeper);
    }
} // namespace OpenRCT2::Zoo
