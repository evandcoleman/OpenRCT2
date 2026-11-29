/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../ride/ted/TrackElemType.h"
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
 * Where overhead track keeps its supports over a pen (M18, D-2804, D-2826): where the piece's track sequence carries a
 * support and, for a support that alternates, where upstream's parity rule paints it (x and y share a parity); a
 * straight level run is thinned further to every `kPylonSpacing`-th tile, taken on x - y so footings fall on every
 * other one of upstream's supports along either axis. The tiles between are open ground the animals walk under. The
 * support paint gate and animal pathing share this predicate, so every footing is a pylon and no pylon is skipped.
 */
namespace OpenRCT2::Zoo
{
    constexpr int32_t kPylonSpacing = 4;

    [[nodiscard]] bool IsFootingTile(const TrackElement& track, const TileCoordsXY& tile);

    // The same, for block `sequence` of a `type` piece that is not built yet (a Query's view of it, M19 review).
    [[nodiscard]] bool IsFootingTile(TrackElemType type, uint8_t sequence, const TileCoordsXY& tile);

    // Whether block `sequence` of a `type` piece paints a support on `tile` outside a pen (M30, D-3787): its sequence carries
    // one, and one that alternates paints only where x and y share a parity. A footing is such a tile, thinned further.
    [[nodiscard]] bool SupportPaints(TrackElemType type, uint8_t sequence, const TileCoordsXY& tile);

    // Whether a support of `track` stands on `tile`: on a footing tile, and on every tile outside the pens in `pens`
    // (null: no pens), where upstream's supports all paint. The paint gate and the animals' map both read this.
    [[nodiscard]] bool TrackSupportStands(const TrackElement& track, const TileCoordsXY& tile, const EnclosureRegistry* pens);

    // Where `track`'s support stands on its tile, from the tile's origin (D-2827): a metal support's anchor as painted,
    // the tile's centre for a wooden one.
    [[nodiscard]] CoordsXY FootingAnchor(const TrackElement& track);
} // namespace OpenRCT2::Zoo
