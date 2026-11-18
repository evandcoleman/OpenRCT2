/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Money.hpp"
#include "../care/Care.h"
#include "../lifecycle/Lifecycle.h"

#include <cstdint>
#include <optional>

namespace OpenRCT2::Zoo
{
    struct Animal;
    class AnimalObject;

    // The animal window's condition line (M11, D-2115): "Ill, day 3" / "Injured" / "Being treated".
    enum class CareStatus : uint8_t
    {
        healthy,
        ill,
        injured,
        beingTreated,
    };

    // The escape line (M11, D-2115): "Escaped, day 2 of 10" / "Sedated" / "Being led home".
    enum class EscapeStatus : uint8_t
    {
        housed,
        escaped,
        sedated,
        ledHome,
    };

    // What the animal window shows about an animal's life (M9) and care (M11). Read-only and UI-free.
    struct AnimalLifeSummary
    {
        bool hasLifecycle{}; // false: the species neither ages nor breeds, so sex, stage and age mean nothing
        AnimalSex sex{ AnimalSex::female };
        LifeStage stage{ LifeStage::adult };
        uint16_t ageDays{};
        std::optional<uint16_t> daysToBirth; // pregnant only: gestation days left (0 = due at the next day start)
        uint8_t expectedYoung{};             // pregnant only
        money64 saleValue{};                 // what AnimalSellAction would refund now (0 in a park without money)
        CareStatus care{ CareStatus::healthy };
        uint16_t conditionDay{}; // ill or injured: 1 on the condition's first day
        EscapeStatus escape{ EscapeStatus::housed };
        uint16_t escapeDay{}; // escaped: 1 on the first day loose; at the deadline it goes to a sanctuary
        uint16_t escapeDeadlineDays{ kEscapeDeadlineDays };
    };

    // `species` may be null (not loaded): the animal then has no lifecycle and sells for nothing.
    [[nodiscard]] AnimalLifeSummary SummariseAnimalLife(const Animal& animal, const AnimalObject* species, bool parkHasMoney);
} // namespace OpenRCT2::Zoo
