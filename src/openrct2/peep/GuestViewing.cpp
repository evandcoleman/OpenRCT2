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
#include "../object/PathAdditionEntry.h"
#include "../scenario/Scenario.h"
#include "../sim/Attraction.h"
#include "../sim/SimModule.h"
#include "../world/Map.h"
#include "../world/tile_element/PathElement.h"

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

        uint8_t FreePositions(const Guest& guest, const PathElement& path, uint8_t edge)
        {
            uint8_t free = kAllPositions;
            if (path.hasAddition() && !path.additionIsGhost())
            {
                const auto* addition = path.getAdditionEntry();
                if (addition != nullptr && addition->flags.has(PathAdditionFlag::isBench))
                    free = kBenchPositions;
            }
            for (auto* peep : EntityTileList<Peep>({ guest.x, guest.y }))
            {
                if (peep->state != PeepState::watching || peep->z != guest.z || (peep->var37 & 3) != edge)
                    continue;
                free &= ~(1u << ((peep->var37 & 0x1C) >> 2));
            }
            return free;
        }

        Sim::AttractionRegistry& ContextAttractions()
        {
            return GetContext()->GetSimModules().attractions();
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

        // Edges without a path connection that face something viewable. No RNG until one does.
        const auto freeEdges = static_cast<uint8_t>(path->getEdges() ^ 0xF);
        uint8_t viewableEdges = 0;
        for (uint8_t edge = 0; edge < kNumOrthogonalDirections; edge++)
        {
            if (!(freeEdges & (1u << edge)))
                continue;
            const auto viewable = attractions.findViewable(gameState, tile, edge);
            if (viewable.has_value() && viewable->provider->canView(gameState, viewable->ref, guest))
                viewableEdges |= 1u << edge;
        }
        if (viewableEdges == 0)
            return false;

        if ((ScenarioRand() & 0xFFFF) >= attractions.viewAttemptChance())
            return false;
        const auto edge = RotateToSetBit(viewableEdges, ScenarioRand() & 3);
        const auto freePositions = FreePositions(guest, *path, edge);
        if (freePositions == 0)
            return false;
        const auto position = RotateToSetBit(freePositions, ScenarioRand() & 3);

        guest.currentRide = RideId::GetNull();
        guest.currentSeat = kSeatFlagAttraction;
        guest.var37 = edge | (position << 2);
        guest.setState(PeepState::watching);
        guest.subState = 0;
        const auto offset = kWatchingPositionOffsets[guest.var37 & 0x1F];
        guest.setDestination(CoordsXY{ guest.x & 0xFFE0, guest.y & 0xFFE0 } + offset, kWatchingDestinationTolerance);
        return true;
    }

    void GuestFinishViewing(Guest& guest)
    {
        GuestFinishViewing(guest, ContextAttractions(), getGameState());
    }

    void GuestFinishViewing(Guest& guest, Sim::AttractionRegistry& attractions, GameState_t& gameState)
    {
        guest.currentSeat &= ~kSeatFlagAttraction;
        const TileCoordsXYZ tile{ guest.nextLoc };
        const auto viewed = attractions.findViewable(gameState, tile, guest.var37 & 3);
        if (!viewed.has_value())
            return;

        const auto satisfaction = viewed->provider->viewSatisfaction(gameState, viewed->ref, guest);
        guest.happinessTarget = static_cast<uint8_t>(
            std::clamp<int32_t>(guest.happinessTarget + satisfaction, 0, kPeepMaxHappiness));
        viewed->provider->onViewed(gameState, viewed->ref, guest, satisfaction);
    }
} // namespace OpenRCT2
