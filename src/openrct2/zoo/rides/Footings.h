/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../world/Location.hpp"

#include <cstdint>

namespace OpenRCT2
{
    struct TrackElement;
}

namespace OpenRCT2::Zoo
{
    class EnclosureRegistry;
}

/**
 * Where overhead track keeps its supports over a pen (M18, D-2804): on every `kPylonSpacing`-th tile of a straight
 * run, and on every tile of a turn, slope, bank or longer piece. The tiles between are open ground the animals walk
 * under. Upstream paints a straight run's supports on the tiles whose x and y share a parity, so the spacing is taken
 * on x - y: footings fall on every other one of upstream's supports, on runs along either axis.
 */
namespace OpenRCT2::Zoo
{
    constexpr int32_t kPylonSpacing = 4;

    [[nodiscard]] bool IsFootingTile(const TrackElement& track, const TileCoordsXY& tile);

    // Whether a support of `track` stands on `tile`: on a footing tile, and on every tile outside the pens in `pens`
    // (null: no pens), where upstream's supports all paint. The paint gate and the animals' map both read this.
    [[nodiscard]] bool TrackSupportStands(const TrackElement& track, const TileCoordsXY& tile, const EnclosureRegistry* pens);
} // namespace OpenRCT2::Zoo
