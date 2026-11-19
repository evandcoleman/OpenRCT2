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
#include "GuestViewHistory.h"
#include "../object/AnimalObject.h"

#include <cstdint>
#include <vector>

namespace OpenRCT2::Zoo
{
    // M1 view satisfaction (PLAN 1.4): appeal * (welfare - kWelfareNeutral) / kViewScale, so
    // appeal 60 at full welfare gives +30 (a toilet visit) and welfare below 64 upsets guests.
    constexpr int32_t kWelfareNeutral = 64;
    constexpr int32_t kViewScale = 382;
    // Money (tenths of a pound) an occupied enclosure adds to the park's value for money per point
    // of AttractionValue (D-401): a full-welfare appeal-60 enclosure is worth £12, like a good gentle ride.
    constexpr money64 kValueForMoneyPerPoint = 2;
    // Park rating points per point of view satisfaction, per occupied enclosure (D-1506): a full-welfare
    // appeal-40 pen (+20) adds 80; a neglected one takes points away.
    constexpr int32_t kRatingPerSatisfactionPoint = 4;
    // A view from a passing ride is worth this fraction of a view from the fence (D-2807).
    constexpr int32_t kRideViewShare = 2;
    // A view across glass, or from a path inside an aviary, is worth a quarter more than one across a fence (M21, D-3111).
    constexpr int32_t kShowcaseViewPercent = 125;
    // A pen with an open encounter kiosk pleases a tenth more, on top of the showcase bonus (M23, D-3313). Derived: it
    // follows the kiosk being open and is saved nowhere.
    constexpr int32_t kKioskViewPercent = 110;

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
    // What guests see of the enclosure's animals now; empty for a null or unknown id.
    EnclosureAudience AudienceOf(EnclosureId enclosure, const SpeciesLookup& speciesLookup);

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
        // "Watching the zebras" for the species that clearly leads the pen by head count, otherwise "Watching the
        // animals" (D-2704).
        [[nodiscard]] std::optional<Sim::ViewingText> viewingText(
            const GameState_t& gameState, Sim::AttractionRef ref) const override;
        // A thought's item is a species index: its plural (D-2707).
        [[nodiscard]] std::optional<StringId> thoughtSubject(uint16_t item) const override;
        // Queueing at an encounter kiosk (M23, D-3307): a willing guest whose view across the kiosk's edge has
        // ended stays and joins its line; guests are held while the line has them; "Waiting to feed the zebras".
        bool queueAfterView(GameState_t& gameState, Sim::AttractionRef ref, Guest& guest) override;
        [[nodiscard]] bool holdsViewer(const GameState_t& gameState, const Guest& guest) const override;
        [[nodiscard]] std::optional<Sim::ViewingText> queueingText(const GameState_t& gameState, const Guest& guest) const override;
        // Records the view, starts the guest's cooldown for this enclosure, adds the pen and its species to
        // the guest's history and updates its favourite species (D-1505).
        void onViewed(GameState_t& gameState, Sim::AttractionRef ref, Guest& guest, int16_t satisfaction) override;
        // A rider passing the enclosure views it (M18, D-2807): half a fence view's satisfaction, then onViewed. False,
        // with nothing changed, while the guest's cooldown runs or the pen holds no animals.
        bool viewFromRide(GameState_t& gameState, EnclosureId enclosure, Guest& guest);

        // Occupied pens the guest hasn't viewed this visit, that would please it and that it can see from a path
        // edge it knows of (D-1503), each with its nearest such edge as the goal. Draws no ScenarioRand.
        void appendCandidates(
            const GameState_t& gameState, Guest& guest, std::vector<Sim::AttractionCandidate>& out) const override;
        // Goals live in ZooState::attractionGoals, keyed by guest and checked against its peepId (D-1502).
        void setGoal(GameState_t& gameState, Guest& guest, const Sim::AttractionCandidate& candidate) override;
        [[nodiscard]] std::optional<Sim::AttractionGoal> goalOf(const GameState_t& gameState, const Guest& guest) const override;
        void clearGoal(GameState_t& gameState, const Guest& guest, Sim::GoalEnd reason) override;
        bool moveGoal(GameState_t& gameState, Guest& guest) override;

        // Each occupied enclosure is one attraction, valued by AttractionValue (D-401), and rated by what viewing
        // it gives guests (D-1506).
        [[nodiscard]] Sim::AttractionContribution contribution(const GameState_t& gameState) const;

        [[nodiscard]] EnclosureAudience audienceOf(EnclosureId enclosure) const;
        // The species living in the pen, sorted and unique.
        [[nodiscard]] std::vector<ObjectEntryIndex> residentSpecies(EnclosureId enclosure) const;

    private:
        void recordInHistory(GuestViewRecord& record, EnclosureId enclosure, const Guest& guest, int16_t satisfaction) const;
        // The species that clearly leads the pen by head count (more animals than any other), if any (D-2704).
        [[nodiscard]] std::optional<ObjectEntryIndex> leadingSpecies(EnclosureId enclosure) const;
        [[nodiscard]] ObjectEntryIndex mostAppealing(const std::vector<ObjectEntryIndex>& species) const;

        SpeciesLookup _speciesLookup;
    };
} // namespace OpenRCT2::Zoo
