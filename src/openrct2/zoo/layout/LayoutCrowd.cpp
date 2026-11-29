/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3792: where a layout's starting guests may stand.

#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/PathElement.h"
#include "../staff/FootpathRoute.h"
#include "LayoutInternal.h"

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        // The path element a node names, or nullptr.
        const PathElement* PathAt(const TileCoordsXYZ& node)
        {
            for (const auto* path : TileElementsView<PathElement>(node))
                if (path->baseHeight == node.z)
                    return path;
            return nullptr;
        }

        // A guest is put down on level, open footpath: a ramp would need its slope worked out, and a queue line belongs to
        // a ride's guests.
        bool IsPlainPath(const PathElement& path)
        {
            return !path.isSloped() && !path.isQueue() && !path.isGhost();
        }
    } // namespace

    std::vector<TileCoordsXYZ> CrowdCandidates(const ParkLayout& layout)
    {
        std::vector<FootpathRoute::Node> starts;
        for (const auto& entrance : layout.entrances)
        {
            const auto front = Across(entrance.tile, entrance.facing);
            for (const auto* path : TileElementsView<PathElement>(front))
                starts.emplace_back(front, path->baseHeight);
        }

        std::vector<TileCoordsXYZ> candidates;
        FootpathRoute::Explore(
            starts,
            [&](const FootpathRoute::Reached& reached) {
                const auto* path = PathAt(reached.node);
                if (path != nullptr && IsPlainPath(*path))
                    candidates.push_back(reached.node);
                return FootpathRoute::Visit::expand;
            },
            FootpathRoute::StaffStepsFrom, FootpathRoute::Waves::merged);
        return candidates;
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
