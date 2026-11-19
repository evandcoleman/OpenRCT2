/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/Money.hpp"
#include "../localisation/StringIdType.h"
#include "../world/Location.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct Guest;
} // namespace OpenRCT2

/**
 * Generic "something guests look at" seam (D-108). Core guest code asks the registry
 * whether a path edge faces an attraction and how much viewing it pleased the guest;
 * modules (the zoo's enclosures, later pools or slopes) provide the answers. Nothing
 * here may name a specific module.
 */
namespace OpenRCT2::Sim
{
    enum class AttractionKind : uint8_t
    {
        ride,
        enclosure,
    };

    struct AttractionRef
    {
        AttractionKind kind{};
        uint16_t id{};

        constexpr bool operator==(const AttractionRef&) const = default;
    };

    class IAttractionProvider;

    // What a guest viewing an attraction is doing, in the guest window and grouped in the guest list (D-2704).
    // `subject`, when not kStringIdNone, is the {STRINGID} argument of both strings.
    struct ViewingText
    {
        StringId singular{ kStringIdNone };
        StringId group{ kStringIdNone };
        StringId subject{ kStringIdNone };
    };

    // Something a guest could head for (D-1501). `draw` is in ride-excitement hundredths, the scale every
    // kind shares; the guest walks to `goalTile` and, for a viewable attraction, looks across `goalEdge`.
    struct AttractionCandidate
    {
        IAttractionProvider* provider{};
        AttractionRef ref;
        int32_t draw{};
        TileCoordsXYZ goalTile;
        Direction goalEdge{};
    };

    // A guest gives up on a goal it hasn't reached in this long (D-1504; about four in-game days).
    constexpr uint32_t kAttractionGoalTimeoutTicks = 2048;

    // Why a goal ended (D-1504).
    enum class GoalEnd : uint8_t
    {
        arrived,     // viewing from the goal edge
        unreachable, // the pathfinder found no way there
        invalid,     // the goal edge no longer views the attraction, or has no free slot
        timedOut,    // not reached within kAttractionGoalTimeoutTicks
        superseded,  // the guest is heading for a ride instead
        left,        // the guest is leaving the park
    };

    // A guest's chosen attraction, kept by the provider that owns it (D-1502).
    struct AttractionGoal
    {
        AttractionRef ref;
        TileCoordsXYZ tile;
        Direction edge{};
        uint32_t chosenTick{};

        constexpr bool operator==(const AttractionGoal&) const = default;
    };

    class IAttractionProvider
    {
    public:
        virtual ~IAttractionProvider() = default;

        // The attraction a guest on `pathTile` sees across `edge`, if any. Must not consume
        // ScenarioRand: guests ask on every waypoint.
        [[nodiscard]] virtual std::optional<AttractionRef> findViewable(
            const GameState_t& gameState, const TileCoordsXYZ& pathTile, Direction edge) const
            = 0;
        // Happiness change for a guest who has finished viewing `ref` (may be negative).
        [[nodiscard]] virtual int16_t viewSatisfaction(
            const GameState_t& gameState, AttractionRef ref, const Guest& guest) const
            = 0;
        // Whether `guest` may view `ref` now (e.g. not again straight after a view). Asked before any
        // ScenarioRand is drawn, so it must not consume any either.
        [[nodiscard]] virtual bool canView(const GameState_t&, AttractionRef, const Guest&) const
        {
            return true;
        }
        // What a guest viewing `ref` is doing; nothing keeps the core "Looking at scenery". Must not consume
        // ScenarioRand: the UI asks every frame.
        [[nodiscard]] virtual std::optional<ViewingText> viewingText(const GameState_t&, AttractionRef) const
        {
            return std::nullopt;
        }
        // The {STRINGID} a module thought names for `item` (a zoo species), if this provider owns such items.
        [[nodiscard]] virtual std::optional<StringId> thoughtSubject(uint16_t /*item*/) const
        {
            return std::nullopt;
        }
        // Records a completed view by `guest`.
        virtual void onViewed(GameState_t& gameState, AttractionRef ref, Guest& guest, int16_t satisfaction) = 0;

        // Queueing (M23, D-3307, D-3308). A guest whose view of `ref` has just ended may stay where it is in the
        // attraction's queue instead of walking on; the provider then marks it (kSeatFlagEncounter) and sends it to its
        // slot. True when it stays. Must not consume ScenarioRand.
        virtual bool queueAfterView(GameState_t&, AttractionRef, Guest&)
        {
            return false;
        }
        // Whether `guest`, marked as queued, still waits in one of this provider's queues. False frees it.
        [[nodiscard]] virtual bool holdsViewer(const GameState_t&, const Guest&) const
        {
            return false;
        }
        // What a guest queued in one of this provider's queues is doing, in place of the viewing words. Must not
        // consume ScenarioRand: the UI asks every frame.
        [[nodiscard]] virtual std::optional<ViewingText> queueingText(const GameState_t&, const Guest&) const
        {
            return std::nullopt;
        }

        // Choice (D-1501). Appends what `guest` could head for now, each with its draw. Called once per
        // pick; module providers must not consume ScenarioRand (the ride adapter reproduces upstream's).
        virtual void appendCandidates(const GameState_t&, Guest&, std::vector<AttractionCandidate>&) const
        {
        }
        // Makes `candidate` (one this provider appended) the guest's goal.
        virtual void setGoal(GameState_t&, Guest&, const AttractionCandidate&)
        {
        }
        // The guest's current goal at one of this provider's attractions, if any (D-1502).
        [[nodiscard]] virtual std::optional<AttractionGoal> goalOf(const GameState_t&, const Guest&) const
        {
            return std::nullopt;
        }
        // Ends the guest's goal at one of this provider's attractions, if it has one.
        virtual void clearGoal(GameState_t&, const Guest&, GoalEnd)
        {
        }
        // The guest reached its goal edge and found it full: moves the goal to another spot of the same attraction
        // that has room, keeping its choice time (D-1504). False when there is no such spot or no goal here.
        virtual bool moveGoal(GameState_t&, Guest&)
        {
            return false;
        }
    };

    struct ViewableAttraction
    {
        IAttractionProvider* provider{};
        AttractionRef ref;
    };

    /**
     * Non-owning list of providers, asked in registration order (fixed at start-up, so
     * the answer is the same on every peer). Also holds the per-waypoint chance that a
     * guest next to an attraction stops to view it.
     */
    class AttractionRegistry
    {
    public:
        // Out of 65536; kViewAttemptAlways makes every eligible waypoint a view (tests).
        static constexpr uint32_t kDefaultViewAttemptChance = 65536 / 4;
        static constexpr uint32_t kViewAttemptAlways = 65536;

        void add(IAttractionProvider& provider);
        // Core providers (rides) go before every module's, so they win draw ties (D-1501).
        void addFirst(IAttractionProvider& provider);

        [[nodiscard]] const std::vector<IAttractionProvider*>& providers() const
        {
            return _providers;
        }

        [[nodiscard]] std::optional<ViewableAttraction> findViewable(
            const GameState_t& gameState, const TileCoordsXYZ& pathTile, Direction edge) const;

        // The words for a guest viewing across `edge` of `pathTile`, from the provider of what it sees.
        [[nodiscard]] std::optional<ViewingText> viewingText(
            const GameState_t& gameState, const TileCoordsXYZ& pathTile, Direction edge) const;

        // Whether some provider keeps the queued `guest` in its queue (M23).
        [[nodiscard]] bool holdsViewer(const GameState_t& gameState, const Guest& guest) const;
        // The first provider's words for a guest waiting in its queue, if any.
        [[nodiscard]] std::optional<ViewingText> queueingText(const GameState_t& gameState, const Guest& guest) const;

        // The first provider's name for a thought's `item`, if any provider has one.
        [[nodiscard]] std::optional<StringId> thoughtSubject(uint16_t item) const;

        // The candidate with the highest draw over every provider. Ties go to the provider registered
        // first, then the lower ref id; draws <= 0 are never picked. Draws no ScenarioRand itself.
        [[nodiscard]] std::optional<AttractionCandidate> pickBest(const GameState_t& gameState, Guest& guest) const;
        // The first provider's goal for `guest`, in registration order.
        [[nodiscard]] std::optional<AttractionGoal> goalOf(const GameState_t& gameState, const Guest& guest) const;
        // Ends the guest's goal with every provider.
        void clearGoal(GameState_t& gameState, const Guest& guest, GoalEnd reason) const;
        // Asks each provider in turn to move the guest's goal to a spot with room; false when none did.
        bool moveGoal(GameState_t& gameState, Guest& guest) const;

        [[nodiscard]] bool empty() const
        {
            return _providers.empty();
        }

        [[nodiscard]] uint32_t viewAttemptChance() const
        {
            return _viewAttemptChance;
        }
        void setViewAttemptChance(uint32_t chance)
        {
            _viewAttemptChance = chance;
        }
        // Off: pickBest ignores every candidate but rides, so guests see pens only by chance (zoo-sim goals=0).
        [[nodiscard]] bool viewGoalsEnabled() const
        {
            return _viewGoalsEnabled;
        }
        void setViewGoalsEnabled(bool enabled)
        {
            _viewGoalsEnabled = enabled;
        }

    private:
        std::vector<IAttractionProvider*> _providers;
        uint32_t _viewAttemptChance{ kDefaultViewAttemptChance };
        bool _viewGoalsEnabled{ true };
    };

    // What a ride-less park loses on the rating's two excitement and intensity terms (CalculateParkRating), and
    // so the most module attractions may add to, or take from, the park rating (D-1506).
    constexpr int32_t kMaxModuleRatingPoints = 300;

    /**
     * What a module's attractions add to the park's ride-based ratings (D-401). Summed over
     * modules and added alongside rides in the park rating and guest generation.
     */
    struct AttractionContribution
    {
        // Open, working attractions. Each counts in the park rating like a ride at full uptime.
        uint32_t count{};
        // Added to the suggested guest maximum (cf. a ride type's BonusValue).
        uint32_t guestCapacity{};
        // Added to the park's total ride value for money, which the entrance fee is judged against.
        money64 valueForMoney{};
        // Added to the park rating, signed, after the core clamps the sum to +/-kMaxModuleRatingPoints (D-1506).
        int32_t ratingPoints{};

        AttractionContribution& operator+=(const AttractionContribution& other)
        {
            count += other.count;
            guestCapacity += other.guestCapacity;
            valueForMoney += other.valueForMoney;
            ratingPoints += other.ratingPoints;
            return *this;
        }
        constexpr bool operator==(const AttractionContribution&) const = default;
    };
} // namespace OpenRCT2::Sim
