/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdint>
#include <functional>
#include <string_view>

namespace OpenRCT2::Zoo
{
    /**
     * Animal care (M11, D-2101). Pure integer rules with no game context: the zoo module builds one CareRecord per
     * animal once a day, calls AdvanceCareDay and applies what comes back; the needs update asks ConditionHealth.
     * The only randomness is the injected CareRng (ScenarioRand in the game), drawn once per animal of a species
     * with a `care` block, in entity list order.
     */
    enum class AnimalCondition : uint8_t
    {
        none,
        ill,
        injured,
        count,
    };

    // Stable names, as the stats JSON and the plugin API report them.
    std::string_view AnimalConditionName(AnimalCondition condition);

    // Chances are out of this many, per day.
    constexpr uint32_t kCareChanceScale = 65536;

    /**
     * A species' `properties.care` (D-2103). Optional: a species without it never falls ill or gets hurt (M10
     * behaviour). The defaults are the values the loader falls back to for a key that is absent or invalid.
     */
    struct CareParams
    {
        uint16_t illnessChance{ 30 }; // per day, out of kCareChanceScale (about 1 in 2200; M12, D-2205)
        uint16_t injuryChance{ 64 };   // per day, out of kCareChanceScale
        uint8_t illnessHealthLoss{ 3 }; // health lost per needs update while ill
        uint8_t injuryHealthCap{ 128 }; // an injured animal's health drifts down to this and stays at or under it

        bool operator==(const CareParams&) const = default;
    };

    // Uniform in [0, max); 0 when max is 0.
    using CareRng = std::function<uint32_t(uint32_t max)>;

    // Neglect: welfare or health under this makes illness kIllnessNeglectFactor times as likely.
    constexpr uint8_t kIllnessNeglectThreshold = 96;
    constexpr uint32_t kIllnessNeglectFactor = 4;
    // A dirty pen: a dung penalty (D-1408) at or above this doubles the illness chance.
    constexpr uint8_t kIllnessDungPenalty = 64;
    constexpr uint32_t kIllnessDungFactor = 2;
    // Escaped or stressed (social at or under this) animals are kInjuryRiskFactor times as likely to get hurt.
    constexpr uint8_t kInjuryStressedSocial = 128;
    constexpr uint32_t kInjuryRiskFactor = 8;
    // An injured animal above its cap loses this much health per needs update until it reaches the cap.
    constexpr uint8_t kInjuryHealthDrift = 2;
    // An escapee still loose on this day of its escape is taken to a sanctuary (D-2112).
    constexpr uint16_t kEscapeDeadlineDays = 10;

    // What the daily roll sees of one animal.
    struct CareInputs
    {
        uint8_t welfare{ 255 };
        uint8_t health{ 255 };
        uint8_t social{ 255 };
        uint8_t dungPenalty{}; // its pen's DungPenalty; 0 when unhoused
        bool escaped{};
        uint8_t illnessBoost{ 1 }; // a harness multiplier (m11-sick); 1 in play

        bool operator==(const CareInputs&) const = default;
    };

    // Daily chances, out of kCareChanceScale and never above it.
    [[nodiscard]] uint32_t IllnessChance(const CareParams& params, const CareInputs& inputs);
    [[nodiscard]] uint32_t InjuryChance(const CareParams& params, const CareInputs& inputs);
    // One draw of rng(kCareChanceScale): below the illness chance falls ill, then the injury band gets hurt.
    [[nodiscard]] AnimalCondition RollCondition(const CareParams& params, const CareInputs& inputs, uint32_t draw);

    /**
     * Health after one needs update. `nextHealth` is what M4's NextHealth gives without a condition.
     * Ill: `illnessHealthLoss` comes off the lower of the two and the animal never recovers. Injured: health above
     * the cap drifts down by kInjuryHealthDrift, and below it may recover only up to the cap; it never dies of it.
     */
    [[nodiscard]] uint8_t ConditionHealth(
        const CareParams& params, AnimalCondition condition, uint8_t health, uint8_t nextHealth);
    // Only illness kills, and only at health 0 (D-2103).
    [[nodiscard]] bool DiesOfCondition(AnimalCondition condition, uint8_t health);
    [[nodiscard]] bool EscapeDeadlineReached(uint16_t escapedDays);

    // One animal as the daily care pass sees it.
    struct CareRecord
    {
        bool hasCare{};  // its species has a `care` block
        bool escaped{};  // loose in the park (unhoused, sedated or being led home)
        bool inCare{};   // sedated or being led home by a keeper: not removed at the deadline (D-2122)
        AnimalCondition condition{ AnimalCondition::none };
        uint16_t conditionDays{}; // days since the condition began: 0 on its first day
        uint16_t escapedDays{};   // days loose: 0 while housed
        CareInputs inputs;

        bool operator==(const CareRecord&) const = default;
    };

    struct CareDay
    {
        CareRecord record;       // a day on
        bool fellIll{};
        bool gotInjured{};
        bool removeEscapee{};    // at or past the escape deadline today, and no keeper has it
    };

    /**
     * One day for one animal. Draws rng exactly once when the species has a `care` block, whatever the animal's
     * state, so one animal's condition never shifts another's draws. A condition already present only ages
     * (conditions never overlap); otherwise the draw may start one. An escapee counts its days loose and is
     * flagged for removal from the deadline day on, unless a keeper has it; a housed animal's count is 0.
     */
    [[nodiscard]] CareDay AdvanceCareDay(const CareParams* params, const CareRecord& record, const CareRng& rng);

    // A vet's treatment: the condition is gone and its days reset.
    [[nodiscard]] CareRecord Treat(const CareRecord& record);

    // Running totals for the stats and the save (schema 8).
    struct CareTotals
    {
        uint32_t illnesses{};
        uint32_t injuries{};
        uint32_t treatments{};
        uint32_t illnessDeaths{};
        uint32_t recaptures{};
        uint32_t escapeesRemoved{};

        bool operator==(const CareTotals&) const = default;
    };
} // namespace OpenRCT2::Zoo
