/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../Identifiers.h"
#include "../enclosure/EnclosureRegistry.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    // Each housed animal drops a pile once per interval (about 4 game days), staggered by entity id.
    constexpr uint32_t kDungIntervalTicks = 2048;
    constexpr uint32_t kDungStaggerTicks = 97;
    // Penalty = kDungPenaltyScale x piles / pen tiles, capped: one pile per tile costs the full cap.
    constexpr uint32_t kDungPenaltyScale = 256;
    constexpr uint8_t kMaxDungPenalty = 128;
    // A pen holds at most one pile per tile; the park at most this many.
    constexpr size_t kMaxDungInPark = 1000;

    // Habitat points (and twice the perceived-welfare points for viewers) lost to dung (D-1408).
    [[nodiscard]] uint8_t DungPenalty(size_t piles, size_t tiles);
    [[nodiscard]] bool IsDungTick(uint32_t currentTicks, EntityId animal);

    struct EnclosureDung
    {
        EnclosureId enclosure;
        uint16_t piles{};
    };

    // Piles per enclosure, by the tile each pile lies on; sorted by enclosure id.
    [[nodiscard]] std::vector<EnclosureDung> CountDungByEnclosure(const EnclosureRegistry& enclosures);
    [[nodiscard]] uint16_t DungIn(std::span<const EnclosureDung> counts, EnclosureId enclosure);
    // Every pile in the park, in a pen or not (the kMaxDungInPark cap).
    [[nodiscard]] size_t CountAllDung();
    // Removes piles on tiles no pen owns: a pen that dissolved or shrank leaves nothing nobody can clean.
    void RemoveStrayDung(GameState_t& gameState, const EnclosureRegistry& enclosures);
} // namespace OpenRCT2::Zoo
