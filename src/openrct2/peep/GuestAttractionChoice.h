/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../sim/Attraction.h"

#include <optional>

namespace OpenRCT2
{
    struct GameState_t;
    struct Guest;
} // namespace OpenRCT2

/**
 * Upstream's GuestPickRideToGoOn, generalised over attraction kinds (PLAN 1.4, D-1501). With only
 * rides on offer it heads for the same ride with the same ScenarioRand draws as upstream.
 */
namespace OpenRCT2
{
    // A walking guest with no ride heading and no attraction goal picks the best candidate from every
    // provider and makes it its goal. Same early returns as upstream (leaving, food or drink in hand,
    // not placed).
    void GuestPickAttractionToGoOn(Guest& guest);
    void GuestPickAttractionToGoOn(Guest& guest, Sim::AttractionRegistry& attractions, GameState_t& gameState);

    // Whether the guest is heading for a module attraction (not a ride; that is guestHeadingToRideId).
    [[nodiscard]] bool GuestHasAttractionGoal(const Guest& guest);

    // The guest's live goal. A goal older than kAttractionGoalTimeoutTicks is ended here (timedOut) and
    // nullopt returned, so every caller sees the same window.
    [[nodiscard]] std::optional<Sim::AttractionGoal> GuestCurrentAttractionGoal(
        Guest& guest, Sim::AttractionRegistry& attractions, GameState_t& gameState);
    [[nodiscard]] std::optional<Sim::AttractionGoal> GuestCurrentAttractionGoal(Guest& guest);

    // Ends the guest's goal, if it has one (no-op otherwise).
    void GuestEndAttractionGoal(Guest& guest, Sim::GoalEnd reason);
} // namespace OpenRCT2
