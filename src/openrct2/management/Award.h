/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/FlagHolder.hpp"
#include "../drawing/ImageIndexType.h"
#include "../localisation/StringIdType.h"

#include <cstdint>
#include <vector>

enum class AwardType : uint16_t
{
    mostUntidy,
    mostTidy,
    bestRollerCoasters,
    bestValue,
    mostBeautiful,
    worstValue,
    safest,
    bestStaff,
    bestFood,
    worstFood,
    bestToilets,
    mostDisappointing,
    bestWaterRides,
    bestCustomDesignedRides,
    mostDazzlingRideColours,
    mostConfusingLayout,
    bestGentleRides,
    count,
};
static_assert(static_cast<uint32_t>(AwardType::count) < 32); // Awards are used in a 32bit bitset

// Upstream's ids are below AwardType::count; park-sim modules may add ids up to 31 (sim/AwardProvider.h).
using AwardTypes = FlagHolder<uint32_t, AwardType>;

struct Award
{
    uint16_t time;
    AwardType type;
};

bool AwardIsPositive(AwardType type);
ImageIndex AwardGetSprite(AwardType type);
StringId AwardGetText(AwardType type);
StringId AwardGetNews(AwardType type);
void AwardGrant(AwardType type);
void AwardReset();
void AwardUpdateAll();
// Drops awards whose type is neither upstream's nor registered by a park-sim module (D-1708).
void AwardDropUnknown(std::vector<Award>& awards);
