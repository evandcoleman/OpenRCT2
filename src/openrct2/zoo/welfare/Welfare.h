/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../care/Care.h"

#include "../encounter/EncounterRules.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace OpenRCT2::Zoo
{
    /**
     * M4 needs and welfare (PLAN 1.3, D-1001). Every need is 0-255 where 255 is fully met.
     * Pure functions only: the Animal entity calls them, and the UI and harness read the
     * same results through Animal::needs() and ComputeWelfare().
     */
    enum class AnimalNeed : uint8_t
    {
        food,
        water,
        space,
        enrichment,
        health,
        habitat, // M5: how well the enclosure suits the species (HabitatScore)
        social,  // M5: at ease with its housemates (no incompatible species)
        count,
    };
    constexpr size_t kAnimalNeedCount = static_cast<size_t>(AnimalNeed::count);

    // Stable lowercase names, as the stats JSON writes them.
    std::string_view AnimalNeedName(AnimalNeed need);

    struct AnimalNeeds
    {
        uint8_t food{ 255 };
        uint8_t water{ 255 };
        uint8_t space{ 255 };
        uint8_t enrichment{ 255 };
        uint8_t health{ 255 };
        uint8_t habitat{ 255 };
        uint8_t social{ 255 };

        [[nodiscard]] uint8_t get(AnimalNeed need) const;
        bool operator==(const AnimalNeeds&) const = default;
    };

    // Weights of the composite, in percent (they sum to 100). M5 scaled the five M4 weights by 0.8 and gave the
    // freed 20 % to habitat (12) and social (8), D-14xx.
    constexpr std::array<uint8_t, kAnimalNeedCount> kNeedWeights = { 20, 20, 12, 12, 16, 12, 8 };
    // An animal is only as well as its worst-met need allows: welfare never exceeds that need plus this.
    constexpr uint8_t kWorstNeedAllowance = 64;

    struct WelfareBreakdown
    {
        uint8_t welfare{};      // min(weightedMean, cap), less the encounter stress (M23)
        uint8_t weightedMean{}; // sum of contributions
        uint8_t cap{};          // lowest need + kWorstNeedAllowance (at most 255)
        uint8_t stress{};       // M23, D-3314: what welfare lost to overused encounters (0 .. kMaxStress)
        AnimalNeed limitingNeed{ AnimalNeed::food }; // the lowest need (first in need order on a tie)
        // Per need: weight x value / 100 (integer). Their sum is weightedMean up to rounding.
        std::array<uint8_t, kAnimalNeedCount> contributions{};
    };

    // `stress` (M23, D-3314) comes off the capped welfare after D-1001 applied its cap: welfare never rises past
    // the cap and never falls more than kMaxStress below it. The cap and the mean are the needs' own.
    [[nodiscard]] WelfareBreakdown ComputeWelfare(const AnimalNeeds& needs, uint8_t stress = 0);

    // Space a group of animals has: 255 when every animal has `tilesPerAnimal` tiles, scaled down below that.
    [[nodiscard]] uint8_t SpaceTarget(uint32_t tiles, uint32_t animals, uint8_t tilesPerAnimal);
    // Enrichment an enclosure offers: 255 once it holds `itemsWanted` items, scaled down below that.
    [[nodiscard]] uint8_t EnrichmentTarget(uint32_t items, uint8_t itemsWanted);
    // Moves `value` toward `target` by at most `step`.
    [[nodiscard]] uint8_t DriftToward(uint8_t value, uint8_t target, uint8_t step);

    // Below this food or water an animal's health falls; at or above kHealthyNeed for both it recovers.
    constexpr uint8_t kCriticalNeed = 48;
    constexpr uint8_t kHealthyNeed = 96;
    constexpr uint8_t kHealthLossPerUpdate = 2;
    constexpr uint8_t kHealthGainPerUpdate = 1;
    // Space and enrichment ease toward what the enclosure offers, per 128-tick needs update.
    constexpr uint8_t kSpaceDriftPerUpdate = 4;
    constexpr uint8_t kEnrichmentDriftPerUpdate = 2;
    // Habitat and social ease toward the enclosure's score for the species, like space.
    constexpr uint8_t kHabitatDriftPerUpdate = 4;
    constexpr uint8_t kSocialDriftPerUpdate = 4;

    [[nodiscard]] uint8_t NextHealth(uint8_t health, uint8_t food, uint8_t water);

    /**
     * What an animal "thinks", for the animal window (M2) and the stats. Derived from its needs
     * every time it is asked, so nothing extra is stored or saved.
     */
    enum class AnimalThought : uint8_t
    {
        escaped,
        hungry,
        thirsty,
        unwell,
        cramped,
        bored,
        homesick, // M5: habitat need low
        stressed, // M5: social need low
        content,
        elderly, // M9: in the last share of its lifespan (D-1906)
        expecting, // M9: pregnant
        ill,       // M11: falling ill (D-2101), listed ahead of unwell
        injured,   // M11: hurt, listed ahead of unwell
        count,
    };

    std::string_view AnimalThoughtName(AnimalThought thought);

    // A need at or below this reads as cramped / bored / unwell.
    constexpr uint8_t kNeedThoughtThreshold = 128;
    // With no complaints and welfare at or above this, the animal is content.
    constexpr uint8_t kContentWelfare = 192;

    struct AnimalThoughtInputs
    {
        AnimalNeeds needs;
        uint8_t welfare{};
        bool isHoused{ true };
        bool isElderly{};
        bool isExpecting{};
        AnimalCondition condition{ AnimalCondition::none }; // M11
        uint8_t hungryThreshold{};
        uint8_t thirstyThreshold{};
    };

    // In AnimalThought order, the most pressing first.
    [[nodiscard]] std::vector<AnimalThought> AnimalThoughtsFor(const AnimalThoughtInputs& inputs);

    // What a guest makes of an enclosure's mean welfare after viewing it.
    enum class ViewReaction : uint8_t
    {
        none,
        happy,
        sad,
    };
    constexpr uint8_t kGuestHappyWelfare = 192;
    constexpr uint8_t kGuestSadWelfare = 96;

    [[nodiscard]] ViewReaction ViewReactionFor(uint8_t meanWelfare);
} // namespace OpenRCT2::Zoo
