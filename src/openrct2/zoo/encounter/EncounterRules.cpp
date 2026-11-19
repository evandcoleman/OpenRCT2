/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EncounterRules.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        [[nodiscard]] bool IsEligible(const ServerCandidate& animal)
        {
            return animal.isHoused && !animal.hasCondition && !animal.isInCare && !animal.isFlying && !animal.isSwimming
                && animal.welfare >= kServerMinWelfare;
        }

        // Fewer sessions today first, then the lower id.
        [[nodiscard]] bool ServesBefore(const ServerCandidate& a, const ServerCandidate& b)
        {
            return a.encountersToday != b.encountersToday ? a.encountersToday < b.encountersToday : a.id < b.id;
        }
    } // namespace

    bool IsWilling(const GuestOffer& guest, money64 price)
    {
        return !guest.hadEncounterThisVisit && guest.cash >= price
            && static_cast<money64>(guest.satisfaction) * kPricePerSatisfactionPoint >= price;
    }

    std::optional<uint32_t> PickServer(std::span<const ServerCandidate> animals)
    {
        const ServerCandidate* best = nullptr;
        for (const auto& animal : animals)
        {
            if (IsEligible(animal) && (best == nullptr || ServesBefore(animal, *best)))
                best = &animal;
        }
        return best == nullptr ? std::nullopt : std::optional<uint32_t>(best->id);
    }

    uint8_t NextStress(uint8_t stress, uint8_t encountersToday, uint8_t dailyPerAnimal)
    {
        const int32_t excess = std::max(0, int32_t{ encountersToday } - int32_t{ dailyPerAnimal });
        const int32_t next = int32_t{ stress } - kStressStep + kStressStep * excess;
        return static_cast<uint8_t>(std::clamp<int32_t>(next, 0, kMaxStress));
    }

    uint8_t ApplyStress(uint8_t cappedWelfare, uint8_t stress)
    {
        const auto drop = std::min<uint8_t>(stress, kMaxStress);
        return static_cast<uint8_t>(cappedWelfare - std::min(cappedWelfare, drop));
    }
} // namespace OpenRCT2::Zoo
