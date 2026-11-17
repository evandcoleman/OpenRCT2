/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EnclosureChoice.h"

#include <cstdlib>
#include <limits>

namespace OpenRCT2::Zoo
{
    int32_t EnclosureDraw(int16_t satisfaction, bool allSpeciesSeen)
    {
        const auto novelty = allSpeciesSeen ? kNoveltyAllSeen : kNoveltyUnseen;
        return kDrawPerSatisfactionPoint * satisfaction * novelty / kNoveltyScale;
    }

    std::optional<ViewEdge> NearestViewEdge(std::span<const ViewEdge> edges, const TileCoordsXY& from)
    {
        std::optional<ViewEdge> nearest;
        auto bestDistance = std::numeric_limits<int32_t>::max();
        for (const auto& edge : edges)
        {
            const auto distance = std::abs(edge.pathTile.x - from.x) + std::abs(edge.pathTile.y - from.y);
            if (distance < bestDistance)
            {
                bestDistance = distance;
                nearest = edge;
            }
        }
        return nearest;
    }

    bool IsWithinSight(const TileCoordsXY& from, const TileCoordsXY& to)
    {
        return std::abs(to.x - from.x) <= kSightRadiusTiles && std::abs(to.y - from.y) <= kSightRadiusTiles;
    }
} // namespace OpenRCT2::Zoo
