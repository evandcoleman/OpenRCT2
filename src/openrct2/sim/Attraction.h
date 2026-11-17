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
        // Records a completed view by `guest`.
        virtual void onViewed(GameState_t& gameState, AttractionRef ref, const Guest& guest, int16_t satisfaction) = 0;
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

        [[nodiscard]] std::optional<ViewableAttraction> findViewable(
            const GameState_t& gameState, const TileCoordsXYZ& pathTile, Direction edge) const;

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

    private:
        std::vector<IAttractionProvider*> _providers;
        uint32_t _viewAttemptChance{ kDefaultViewAttemptChance };
    };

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

        AttractionContribution& operator+=(const AttractionContribution& other)
        {
            count += other.count;
            guestCapacity += other.guestCapacity;
            valueForMoney += other.valueForMoney;
            return *this;
        }
        constexpr bool operator==(const AttractionContribution&) const = default;
    };
} // namespace OpenRCT2::Sim
