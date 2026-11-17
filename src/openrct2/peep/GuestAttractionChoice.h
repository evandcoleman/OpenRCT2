/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

namespace OpenRCT2
{
    struct GameState_t;
    struct Guest;
} // namespace OpenRCT2

namespace OpenRCT2::Sim
{
    class AttractionRegistry;
}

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
} // namespace OpenRCT2
