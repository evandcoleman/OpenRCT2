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

#include <functional>
#include <vector>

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
     * What says a barrier ring is a pen and not a decorative fence (M19 review): synced state only. A ring of walls
     * around a flat ride or a station is not a pen, so building inside it is no business of the zoo's.
     */
    struct PenEvidence
    {
        // True where a registered enclosure covers the tile. Null: none do.
        std::function<bool(const TileCoordsXY&)> registered;
        // Where animals stand that no registered enclosure houses: a ring a ride has already broken still holds them.
        std::vector<TileCoordsXY> looseAnimals;
    };

    /**
     * Whether `tile` is in a pen: a registered enclosure covers it, or it is in a closed barrier ring (on owned land,
     * under the enclosure size cap, with no footpath inside, ride parts ignored, so a ring a ride already breaks is
     * still a pen to the next piece) that holds a loose animal (D-2902). A ring with no animal is a fence, not a pen.
     * The registry alone is not trusted for rings: it can be stale in a game action's Query.
     */
    [[nodiscard]] bool IsInPen(const IEnclosureMapView& view, const PenEvidence& evidence, const TileCoordsXY& tile);

    /**
     * The message refusing to build `kind` on `tile`, or kStringIdNone when it may be built. A track piece is refused
     * when its `underside` (world z) is below the pen's clearance, the same comparison that breaks the pen
     * (D-2805, EnclosureMapView::contents); a maze piece or an entrance or exit is refused at any height (D-2903).
     */
    [[nodiscard]] StringId RefuseBuildInPen(
        const IEnclosureMapView& view, const PenEvidence& evidence, BuildKind kind, const TileCoordsXY& tile, int32_t underside);

    /**
     * Whether `tile` is a pen tile where overhead track stands, or may stand, a support (D-2904). A trough, food or an
     * animal is not placed there: the support is an obstacle animals path around (D-2815).
     */
    [[nodiscard]] bool IsFootingInPen(const IEnclosureMapView& view, const PenEvidence& evidence, const TileCoordsXY& tile);
} // namespace OpenRCT2::Zoo
