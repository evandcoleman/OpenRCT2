/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "GuestViewing.h"

#include "../Context.h"
#include "../GameState.h"
#include "../entity/EntityList.h"
#include "../entity/Guest.h"
#include "../management/Finance.h"
#include "../object/PathAdditionEntry.h"
#include "../scenario/Scenario.h"
#include "../sim/Attraction.h"
#include "../sim/SimModule.h"
#include "../world/Map.h"
#include "../world/Park.h"
#include "../world/tile_element/PathElement.h"
#include "GuestAttractionChoice.h"

#include <algorithm>

namespace OpenRCT2
{
    namespace
    {
        // Same fitness limits as ride watching (Guest::updateWalking).
        constexpr uint8_t kMaxNauseaToView = 140;
        constexpr uint8_t kMaxToiletToView = 140;
        // Watching slots per edge; a bench leaves only the two corner slots free (as for rides).
        constexpr uint8_t kAllPositions = 0b1111;
        constexpr uint8_t kBenchPositions = 0b1001;
        constexpr int32_t kWatchingDestinationTolerance = 3;

        bool FitToView(const Guest& guest)
        {
            return !guest.peepFlags.has(PeepFlag::leavingPark) && guest.nausea <= kMaxNauseaToView
                && guest.toilet <= kMaxToiletToView;
        }

        // Rotates from `start` to the first set bit of `mask` (non-zero, 4 bits).
        uint8_t RotateToSetBit(uint8_t mask, uint8_t start)
        {
            auto bit = static_cast<uint8_t>(start & 3);
            while (!(mask & (1u << bit)))
                bit = (bit + 1) & 3;
            return bit;
        }

        // Watching positions free across `edge` of the path at `at` (world coordinates of the walking surface).
        uint8_t FreePositions(const CoordsXYZ& at, const PathElement& path, uint8_t edge)
        {
            uint8_t free = kAllPositions;
            if (path.hasAddition() && !path.additionIsGhost())
            {
                const auto* addition = path.getAdditionEntry();
                if (addition != nullptr && addition->flags.has(PathAdditionFlag::isBench))
                    free = kBenchPositions;
            }
            for (auto* peep : EntityTileList<Peep>(at))
            {
                if (peep->state != PeepState::watching || peep->z != at.z || (peep->var37 & 3) != edge)
                    continue;
                free &= ~(1u << ((peep->var37 & 0x1C) >> 2));
            }
            return free;
        }

        Sim::AttractionRegistry& ContextAttractions()
        {
            return GetContext()->GetSimModules().attractions();
        }

        void StartViewing(Guest& guest, uint8_t edge, uint8_t position)
        {
            guest.currentRide = RideId::GetNull();
            guest.currentSeat = kSeatFlagAttraction;
            guest.var37 = edge | (position << 2);
            guest.setState(PeepState::watching);
            guest.subState = 0;
            const auto offset = kWatchingPositionOffsets[guest.var37 & 0x1F];
            guest.setDestination(CoordsXY{ guest.x & 0xFFE0, guest.y & 0xFFE0 } + offset, kWatchingDestinationTolerance);
        }

        bool HasDonationBox(const PathElement& path)
        {
            if (!path.hasAddition() || path.additionIsGhost())
                return false;
            const auto* addition = path.getAdditionEntry();
            return addition != nullptr && addition->flags.has(PathAdditionFlag::isDonationBox);
        }

        // D-1507: satisfaction x 10p, capped at the guest's cash. Nothing in no-money parks.
        void Donate(Guest& guest, const TileCoordsXYZ& tile, int16_t satisfaction, GameState_t& gameState)
        {
            if (satisfaction <= 0 || gameState.park.flags.has(ParkFlag::noMoney))
                return;
            const auto* path = MapGetPathElementAt(tile);
            if (path == nullptr || !HasDonationBox(*path))
                return;
            const auto donation = std::min<money64>(guest.cashInPocket, satisfaction * kDonationPerSatisfactionPoint);
            if (donation <= 0)
                return;
            guest.spendMoney(donation, ExpenditureType::donations);
        }

        // D-1504: on its goal tile a guest views across the goal edge without the chance or edge roll (it came
        // for this). It still draws for a free slot. The goal ends either way: arrived, or invalid when the edge
        // no longer shows the attraction or has no slot free.
        bool ArriveAtGoal(
            Guest& guest, const Sim::AttractionGoal& goal, const PathElement& path, Sim::AttractionRegistry& attractions,
            GameState_t& gameState)
        {
            const TileCoordsXYZ tile{ guest.nextLoc };
            const bool isFreeEdge = goal.edge < kNumOrthogonalDirections && !(path.getEdges() & (1u << goal.edge));
            const auto viewable = isFreeEdge ? attractions.findViewable(gameState, tile, goal.edge) : std::nullopt;
            const bool isStillThere = viewable.has_value() && viewable->ref == goal.ref
                && viewable->provider->canView(gameState, viewable->ref, guest);
            const auto freePositions = isStillThere ? FreePositions(guest.getLocation(), path, goal.edge) : uint8_t{ 0 };
            if (freePositions == 0)
            {
                // A crowd at the goal edge sends the guest on to another spot of the same attraction.
                if (!isStillThere || !attractions.moveGoal(gameState, guest))
                    attractions.clearGoal(gameState, guest, Sim::GoalEnd::invalid);
                return false;
            }
            StartViewing(guest, goal.edge, RotateToSetBit(freePositions, ScenarioRand() & 3));
            attractions.clearGoal(gameState, guest, Sim::GoalEnd::arrived);
            return true;
        }
    } // namespace

    bool GuestTryViewAttraction(Guest& guest)
    {
        return GuestTryViewAttraction(guest, ContextAttractions(), getGameState());
    }

    bool GuestTryViewAttraction(Guest& guest, Sim::AttractionRegistry& attractions, GameState_t& gameState)
    {
        if (attractions.empty() || !FitToView(guest))
            return false;
        if (guest.getNextIsSurface() || guest.getNextIsSloped())
            return false;
        const TileCoordsXYZ tile{ guest.nextLoc };
        const auto* path = MapGetPathElementAt(tile);
        if (path == nullptr)
            return false;

        const auto goal = GuestCurrentAttractionGoal(guest, attractions, gameState);
        if (goal.has_value() && goal->tile == tile)
            return ArriveAtGoal(guest, *goal, *path, attractions, gameState);

        // Edges without a path connection that face something viewable. No RNG until one does. A guest with a
        // goal saves its goal attraction for the goal edge.
        const auto freeEdges = static_cast<uint8_t>(path->getEdges() ^ 0xF);
        uint8_t viewableEdges = 0;
        for (uint8_t edge = 0; edge < kNumOrthogonalDirections; edge++)
        {
            if (!(freeEdges & (1u << edge)))
                continue;
            const auto viewable = attractions.findViewable(gameState, tile, edge);
            if (!viewable.has_value() || (goal.has_value() && viewable->ref == goal->ref))
                continue;
            if (viewable->provider->canView(gameState, viewable->ref, guest))
                viewableEdges |= 1u << edge;
        }
        if (viewableEdges == 0)
            return false;

        if ((ScenarioRand() & 0xFFFF) >= attractions.viewAttemptChance())
            return false;
        const auto edge = RotateToSetBit(viewableEdges, ScenarioRand() & 3);
        const auto freePositions = FreePositions(guest.getLocation(), *path, edge);
        if (freePositions == 0)
            return false;
        StartViewing(guest, edge, RotateToSetBit(freePositions, ScenarioRand() & 3));
        return true;
    }

    bool HasFreeViewSlot(const TileCoordsXYZ& pathTile, Direction edge)
    {
        const auto* path = MapGetPathElementAt(pathTile);
        return path != nullptr && FreePositions(pathTile.toCoordsXYZ(), *path, edge) != 0;
    }

    bool GuestFinishViewing(Guest& guest)
    {
        return GuestFinishViewing(guest, ContextAttractions(), getGameState());
    }

    bool GuestFinishViewing(Guest& guest, Sim::AttractionRegistry& attractions, GameState_t& gameState)
    {
        guest.currentSeat &= ~kSeatFlagAttraction;
        const TileCoordsXYZ tile{ guest.nextLoc };
        const auto viewed = attractions.findViewable(gameState, tile, guest.var37 & 3);
        if (!viewed.has_value())
            return false;

        const auto satisfaction = viewed->provider->viewSatisfaction(gameState, viewed->ref, guest);
        guest.happinessTarget = static_cast<uint8_t>(
            std::clamp<int32_t>(guest.happinessTarget + satisfaction, 0, kPeepMaxHappiness));
        viewed->provider->onViewed(gameState, viewed->ref, guest, satisfaction);
        Donate(guest, tile, satisfaction, gameState);
        return viewed->provider->queueAfterView(gameState, viewed->ref, guest);
    }

    bool GuestHeldInQueue(Guest& guest)
    {
        return GuestHeldInQueue(guest, ContextAttractions(), getGameState());
    }

    bool GuestHeldInQueue(Guest& guest, Sim::AttractionRegistry& attractions, const GameState_t& gameState)
    {
        if (attractions.holdsViewer(gameState, guest))
            return true;
        // Nobody keeps it any more: it stops queueing and, with its stand timer nearly out, walks on.
        guest.currentSeat &= ~kSeatFlagEncounter;
        guest.timeToStand = 1;
        return false;
    }
} // namespace OpenRCT2
