/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M25b (D-3714): how a layout pen's fence meets the built ground. Everything is read from the map the builder made, so
// a layout that the generator thinks is fine but the loader settled differently shows up here.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/layout/ParkLayout.h>
#include <vector>

namespace OpenRCT2::ZooTest
{
    // How much higher one end of a tile's edge is than the other, in land steps (0 for a flat edge). Edge e (0 = -x, 1 = +y,
    // 2 = +x, 3 = -y) runs between corners (e + 2) % 4 and (e + 3) % 4.
    inline int32_t EdgeRiseSteps(const TileCoordsXY& tile, Direction edge)
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        const auto base = surface->baseHeight;
        const auto slope = surface->getSlope();
        const auto a = MapGetCornerHeight(base, slope, (edge + 2) % 4);
        const auto b = MapGetCornerHeight(base, slope, (edge + 3) % 4);
        return std::abs(a - b) / 2;
    }

    inline std::vector<Zoo::PenEdge> FenceEdges(const Zoo::Layout::LayoutPen& pen)
    {
        std::vector<TileCoordsXY> tiles;
        for (const auto& rect : pen.rects)
            for (int32_t y = rect.y0; y <= rect.y1; y++)
                for (int32_t x = rect.x0; x <= rect.x1; x++)
                    tiles.emplace_back(x, y);
        return Zoo::PenBoundaryEdges(tiles);
    }

    // The pen's fence edges that climb or fall.
    inline size_t SlopedFenceEdges(const Zoo::Layout::LayoutPen& pen)
    {
        const auto edges = FenceEdges(pen);
        return static_cast<size_t>(std::count_if(edges.begin(), edges.end(), [](const Zoo::PenEdge& e) {
            return EdgeRiseSteps(e.tile, e.edge) != 0;
        }));
    }

    // The steepest fence edge of the pen, in land steps.
    inline int32_t SteepestFenceEdge(const Zoo::Layout::LayoutPen& pen)
    {
        int32_t steepest = 0;
        for (const auto& e : FenceEdges(pen))
            steepest = std::max(steepest, EdgeRiseSteps(e.tile, e.edge));
        return steepest;
    }
} // namespace OpenRCT2::ZooTest
