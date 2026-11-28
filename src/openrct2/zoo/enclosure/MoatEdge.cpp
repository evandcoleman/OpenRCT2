/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "MoatEdge.h"

#include "../../world/Direction.hpp"
#include "../../world/Map.h"
#include "../welfare/Habitat.h"

namespace OpenRCT2::Zoo
{
    std::optional<MoatKind> MoatOnEdge(const IEnclosureMapView& view, const TileCoordsXY& from, Direction direction)
    {
        const auto far = from + TileCoordsXY{ CoordsDirectionDelta[direction] };
        if (!view.isValid(from) || !view.isValid(far))
            return std::nullopt;
        const auto farDepth = view.contents(far).waterDepth;
        if (farDepth >= kDeepWaterDepthZ)
            return view.contents(from).waterDepth < kDeepWaterDepthZ ? std::optional{ MoatKind::water } : std::nullopt;
        const auto drop = view.edgeLowZ(from, direction) - view.edgeTopZ(far, DirectionReverse(direction));
        return drop >= kMoatMinDropZ ? std::optional{ MoatKind::dry } : std::nullopt;
    }
} // namespace OpenRCT2::Zoo
