/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "GuestAttractionChoice.h"

#include "../Context.h"
#include "../GameState.h"
#include "../entity/Guest.h"
#include "../sim/Attraction.h"
#include "../sim/SimModule.h"

namespace OpenRCT2
{
    namespace
    {
        Sim::AttractionRegistry& ContextAttractions()
        {
            return GetContext()->GetSimModules().attractions();
        }
    } // namespace

    void GuestPickAttractionToGoOn(Guest& guest)
    {
        GuestPickAttractionToGoOn(guest, ContextAttractions(), getGameState());
    }

    // rct2: 0x00695DD2 (GuestPickRideToGoOn)
    void GuestPickAttractionToGoOn(Guest& guest, Sim::AttractionRegistry& attractions, GameState_t& gameState)
    {
        if (guest.state != PeepState::walking)
            return;
        if (!guest.guestHeadingToRideId.IsNull())
            return;
        if (guest.peepFlags.has(PeepFlag::leavingPark))
            return;
        if (guest.hasFoodOrDrink())
            return;
        if (guest.x == kLocationNull)
            return;
        if (attractions.goalOf(gameState, guest).has_value())
            return;

        if (const auto best = attractions.pickBest(gameState, guest); best.has_value())
            best->provider->setGoal(gameState, guest, *best);
    }

    bool GuestHasAttractionGoal(const Guest& guest)
    {
        return ContextAttractions().goalOf(getGameState(), guest).has_value();
    }

    std::optional<Sim::AttractionGoal> GuestCurrentAttractionGoal(
        Guest& guest, Sim::AttractionRegistry& attractions, GameState_t& gameState)
    {
        const auto goal = attractions.goalOf(gameState, guest);
        if (!goal.has_value())
            return std::nullopt;
        if (gameState.currentTicks - goal->chosenTick > Sim::kAttractionGoalTimeoutTicks)
        {
            attractions.clearGoal(gameState, guest, Sim::GoalEnd::timedOut);
            return std::nullopt;
        }
        return goal;
    }

    std::optional<Sim::AttractionGoal> GuestCurrentAttractionGoal(Guest& guest)
    {
        return GuestCurrentAttractionGoal(guest, ContextAttractions(), getGameState());
    }

    void GuestEndAttractionGoal(Guest& guest, Sim::GoalEnd reason)
    {
        auto& attractions = ContextAttractions();
        auto& gameState = getGameState();
        if (attractions.goalOf(gameState, guest).has_value())
            attractions.clearGoal(gameState, guest, reason);
    }
} // namespace OpenRCT2
