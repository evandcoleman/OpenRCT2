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

namespace OpenRCT2
{
    /**
     * Rides on the attraction choice seam (D-1501). Offers upstream's best ride for a guest
     * (GuestFindBestRideToGoOn, with exactly its ScenarioRand draws) at draw = its excitement, and
     * heading for it is upstream's guestHeadingToRideId. Rides are never "viewed": guests watching
     * rides stay upstream's GuestFindRideToLookAt. The Context registers it before every module.
     */
    class RideAttractionProvider final : public Sim::IAttractionProvider
    {
    public:
        [[nodiscard]] std::optional<Sim::AttractionRef> findViewable(
            const GameState_t& gameState, const TileCoordsXYZ& pathTile, Direction edge) const override;
        [[nodiscard]] int16_t viewSatisfaction(
            const GameState_t& gameState, Sim::AttractionRef ref, const Guest& guest) const override;
        void onViewed(GameState_t& gameState, Sim::AttractionRef ref, Guest& guest, int16_t satisfaction) override;

        void appendCandidates(
            const GameState_t& gameState, Guest& guest, std::vector<Sim::AttractionCandidate>& out) const override;
        // What GuestPickRideToGoOn did once it had a ride: head there, and glance at the map.
        void setGoal(GameState_t& gameState, Guest& guest, const Sim::AttractionCandidate& candidate) override;
    };
} // namespace OpenRCT2
