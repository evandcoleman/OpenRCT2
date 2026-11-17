/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../sim/Attraction.h"
#include "../ZooIdentifiers.h"
#include "../object/AnimalObject.h"

#include <cstdint>

namespace OpenRCT2::Zoo
{
    // M1 view satisfaction (PLAN 1.4): appeal * (welfare - kWelfareNeutral) / kViewScale, so
    // appeal 60 at full welfare gives +30 (a toilet visit) and welfare below 64 upsets guests.
    constexpr int32_t kWelfareNeutral = 64;
    constexpr int32_t kViewScale = 382;
    // Money (tenths of a pound) an occupied enclosure adds to the park's value for money per point
    // of AttractionValue (D-401): a full-welfare appeal-60 enclosure is worth £12, like a good gentle ride.
    constexpr money64 kValueForMoneyPerPoint = 2;

    // What guests see of one enclosure's animals.
    struct EnclosureAudience
    {
        uint16_t animals{};
        uint32_t appealSum{};  // species appeal, summed over its animals
        uint32_t welfareSum{}; // 0-255 each
        uint8_t dungPenalty{}; // DungPenalty of the pen: viewers see welfare this much / 2 lower (D-1408)
    };

    // Satisfaction of a guest who viewed animals with these sums. 0 with no animals.
    int16_t ViewSatisfaction(const EnclosureAudience& audience);
    // Mean appeal x mean welfare / 255 (0-100) of an occupied enclosure; 0 with no animals.
    uint32_t AttractionValue(const EnclosureAudience& audience);

    /**
     * Enclosures as attractions (D-108): a guest on a view-edge path tile sees an enclosure
     * that holds at least one animal, provided the edge has no wall or only transparent
     * ones at eye height (D-120).
     */
    class EnclosureAttractionProvider final : public Sim::IAttractionProvider
    {
    public:
        explicit EnclosureAttractionProvider(SpeciesLookup speciesLookup);

        [[nodiscard]] std::optional<Sim::AttractionRef> findViewable(
            const GameState_t& gameState, const TileCoordsXYZ& pathTile, Direction edge) const override;
        [[nodiscard]] int16_t viewSatisfaction(
            const GameState_t& gameState, Sim::AttractionRef ref, const Guest& guest) const override;
        // False while the guest's cooldown for this enclosure runs (D-805).
        [[nodiscard]] bool canView(const GameState_t& gameState, Sim::AttractionRef ref, const Guest& guest) const override;
        // Records the view and starts the guest's cooldown for this enclosure.
        void onViewed(GameState_t& gameState, Sim::AttractionRef ref, Guest& guest, int16_t satisfaction) override;

        // Each occupied enclosure is one attraction, valued by AttractionValue (D-401).
        [[nodiscard]] Sim::AttractionContribution contribution(const GameState_t& gameState) const;

        [[nodiscard]] EnclosureAudience audienceOf(EnclosureId enclosure) const;

    private:
        SpeciesLookup _speciesLookup;
    };
} // namespace OpenRCT2::Zoo
