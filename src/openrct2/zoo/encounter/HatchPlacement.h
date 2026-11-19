/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../localisation/StringIdType.h"
#include "../../object/ObjectTypes.h"
#include "../../world/Location.hpp"

#include <cstdint>

namespace OpenRCT2::Zoo
{
    class IEnclosureMapView;

    // Whether the loaded wall object `entry` is an encounter hatch: it carries the "encounter" tag (M23, D-3302).
    [[nodiscard]] bool IsEncounterWallObject(ObjectEntryIndex entry);

    // A hatch about to be placed (M23, D-3303): on `edge` of `tile`, its base at `baseZ` and its top at `topZ` (world z).
    struct HatchAttempt
    {
        TileCoordsXY tile;
        Direction edge{};
        int32_t baseZ{};
        int32_t topZ{};
    };

    /**
     * The message refusing this hatch, or kStringIdNone (D-3303). One side of the edge needs a footpath at the hatch's
     * base z (within a gate's step, kGateMaxStep) and the other side must not be a path. A hatch is refused on an
     * aviary: the edge counted as net (a hatch is only a fence), a ring that is net everywhere else makes an aviary.
     * A pure function of the view, so the Query decides alike on the server and every peer.
     */
    [[nodiscard]] StringId RefuseHatchPlacement(const IEnclosureMapView& view, const HatchAttempt& attempt);
} // namespace OpenRCT2::Zoo
