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

#include <cstdint>
#include <optional>
#include <string_view>

namespace OpenRCT2::Zoo
{
    /**
     * A species' paid-encounter terms (M23, D-3304): `properties.encounter`. Optional: a species without the block
     * has no encounters. Like the care block (D-2103), a bad value falls back to the default or is clamped, with a
     * warning; only a missing or unknown `kind` drops the block, since the kind has no sensible default.
     */
    enum class EncounterKind : uint8_t
    {
        feed, // the guest feeds the animal
        meet, // the guest meets it
    };

    // The JSON spelling of a kind; nullopt for anything else.
    constexpr std::optional<EncounterKind> EncounterKindFromName(std::string_view name)
    {
        if (name == "feed")
            return EncounterKind::feed;
        if (name == "meet")
            return EncounterKind::meet;
        return std::nullopt;
    }

    // A price is raw money64 (10 to the pound, so 30 is £3.00) and at most £100.
    constexpr money64 kMaxEncounterPrice = 1000;
    constexpr uint8_t kMaxEncounterDailyPerAnimal = 100;

    struct EncounterSpec
    {
        EncounterKind kind{ EncounterKind::feed };
        money64 price{ 30 };
        // Sessions one animal takes in a day before it starts to stress (D-3314); at least 1.
        uint8_t dailyPerAnimal{ 6 };

        bool operator==(const EncounterSpec&) const = default;
    };
} // namespace OpenRCT2::Zoo
