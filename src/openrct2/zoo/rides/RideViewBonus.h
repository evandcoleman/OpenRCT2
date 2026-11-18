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
#include "../ZooIdentifiers.h"
#include "../object/AnimalObject.h"

#include <cstdint>
#include <span>
#include <vector>

/**
 * A ride's view of the pens (M18, D-2806). A ride sees every pen tile within one tile (Chebyshev) of its track, over it
 * or alongside, and its excitement rises with the pen tiles it sees times what each pen's animals are worth to watch.
 * Computed in the rating pass from the live map; nothing is saved.
 */
namespace OpenRCT2::Zoo
{
    class EnclosureRegistry;

    // Bonus (excitement hundredths) per seen pen tile per point of AttractionValue, as a divisor: a monorail that sees
    // 18 tiles of a pen worth 40 gains 18 x 40 / 16 = +0.45.
    constexpr uint32_t kRideViewBonusDivisor = 16;
    // The most a ride gains from its view: +1.00 excitement.
    constexpr int32_t kRideViewBonusCap = 100;

    struct PenView
    {
        EnclosureId pen;
        uint32_t tilesSeen{};
        uint32_t attraction{}; // AttractionValue of the pen's animals
    };

    // The pens `ride` sees, in enclosure id order; pens it sees no tile of are left out.
    [[nodiscard]] std::vector<PenView> PensSeenByRide(
        RideId ride, const EnclosureRegistry& pens, const SpeciesLookup& speciesLookup);

    // The excitement bonus for these views, capped at kRideViewBonusCap.
    [[nodiscard]] int32_t RideViewExcitementBonus(std::span<const PenView> views);
} // namespace OpenRCT2::Zoo
