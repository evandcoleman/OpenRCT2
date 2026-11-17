/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../enclosure/EnclosureDetector.h"

#include <cstdint>
#include <optional>
#include <span>

/**
 * How much an enclosure draws a guest, and where the guest heads to see it (D-1503). Pure: the
 * provider gathers what the guest knows and passes it in.
 */
namespace OpenRCT2::Zoo
{
    // On the ride-excitement scale (hundredths): a full-welfare appeal-40 pen (+20) draws 3.20.
    constexpr int32_t kDrawPerSatisfactionPoint = 16;
    // Novelty out of kNoveltyScale: a pen with a species the guest hasn't seen draws in full, a pen of
    // species it has all seen this visit draws half.
    constexpr int32_t kNoveltyScale = 4;
    constexpr int32_t kNoveltyUnseen = 4;
    constexpr int32_t kNoveltyAllSeen = 2;
    // Like GuestFindRidesToGoOn: without a map a guest only knows of what is within 10 tiles.
    constexpr int32_t kSightRadiusTiles = 10;

    [[nodiscard]] int32_t EnclosureDraw(int16_t satisfaction, bool allSpeciesSeen);

    // The edge with the smallest Manhattan distance from `from`; ties go to the earlier edge.
    [[nodiscard]] std::optional<ViewEdge> NearestViewEdge(std::span<const ViewEdge> edges, const TileCoordsXY& from);

    // Within the kSightRadiusTiles square around `from` (GuestFindRidesToGoOn's area).
    [[nodiscard]] bool IsWithinSight(const TileCoordsXY& from, const TileCoordsXY& to);
} // namespace OpenRCT2::Zoo
