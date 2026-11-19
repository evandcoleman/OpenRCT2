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
#include "IEnclosureMapView.h"

/**
 * Build rules for pens (M19, D-2901). Pure functions of an IEnclosureMapView, so the game actions' Query can call
 * them on the server and every peer agrees: they read the map and the loaded objects, never per-machine state.
 */
namespace OpenRCT2::Zoo
{
    enum class BuildKind : uint8_t
    {
        track,    // a track piece, measured by its underside
        maze,     // a maze piece
        entrance, // a ride entrance or exit
    };

    /**
     * Whether `tile` is in a pen, or would be but for its ride parts (D-2902): a closed barrier ring on owned land,
     * under the enclosure size cap, with no footpath inside. Ride track and entrances already in the ring do not
     * count, so a ring a ride already breaks is still a pen to the next piece. The registry is not consulted: it can
     * be stale in a game action's Query.
     */
    [[nodiscard]] bool IsInPen(const IEnclosureMapView& view, const TileCoordsXY& tile);

    /**
     * The message refusing to build `kind` on `tile`, or kStringIdNone when it may be built. A track piece is refused
     * when its `underside` (world z) is below the pen's clearance, the same comparison that breaks the pen
     * (D-2805, EnclosureMapView::contents); a maze piece or an entrance or exit is refused at any height (D-2903).
     */
    [[nodiscard]] StringId RefuseBuildInPen(const IEnclosureMapView& view, BuildKind kind, const TileCoordsXY& tile, int32_t underside);

    /**
     * Whether `tile` is a pen tile where overhead track stands, or may stand, a support (D-2904). A trough, food or an
     * animal is not placed there: the support is an obstacle animals path around (D-2815).
     */
    [[nodiscard]] bool IsFootingInPen(const IEnclosureMapView& view, const TileCoordsXY& tile);
} // namespace OpenRCT2::Zoo
