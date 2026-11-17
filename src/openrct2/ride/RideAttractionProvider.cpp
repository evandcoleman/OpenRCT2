/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "RideAttractionProvider.h"

#include "../entity/Guest.h"
#include "../ride/ShopItem.h"
#include "Ride.h"

#include <algorithm>

namespace OpenRCT2
{
    namespace
    {
        // A rated ride upstream would pick must stay pickable: the seam ignores draws <= 0.
        constexpr int32_t kMinRideDraw = 1;
        constexpr uint8_t kHeadingLostCountdown = 200;
    } // namespace

    std::optional<Sim::AttractionRef> RideAttractionProvider::findViewable(
        const GameState_t&, const TileCoordsXYZ&, Direction) const
    {
        return std::nullopt;
    }

    int16_t RideAttractionProvider::viewSatisfaction(const GameState_t&, Sim::AttractionRef, const Guest&) const
    {
        return 0;
    }

    void RideAttractionProvider::onViewed(GameState_t&, Sim::AttractionRef, Guest&, int16_t)
    {
    }

    void RideAttractionProvider::appendCandidates(
        const GameState_t&, Guest& guest, std::vector<Sim::AttractionCandidate>& out) const
    {
        const auto* ride = GuestFindBestRideToGoOn(guest);
        if (ride == nullptr)
            return;
        Sim::AttractionCandidate candidate;
        candidate.ref = { Sim::AttractionKind::ride, ride->id.ToUnderlying() };
        candidate.draw = std::max<int32_t>(ride->ratings.excitement, kMinRideDraw);
        out.push_back(candidate);
    }

    void RideAttractionProvider::setGoal(GameState_t&, Guest& guest, const Sim::AttractionCandidate& candidate)
    {
        guest.guestHeadingToRideId = RideId::FromUnderlying(candidate.ref.id);
        guest.guestIsLostCountdown = kHeadingLostCountdown;
        guest.resetPathfindGoal();
        guest.windowInvalidateFlags |= PEEP_INVALIDATE_PEEP_ACTION;

        // Make peep look at their map if they have one
        if (guest.hasItem(ShopItem::map))
        {
            guest.readMap();
        }
    }
} // namespace OpenRCT2
