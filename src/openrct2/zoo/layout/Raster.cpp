/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Raster.h"

#include <algorithm>

namespace OpenRCT2::Zoo::Layout
{
    namespace
    {
        // The first tile x that is not west of an edge crossing the row, in doubled coordinates. The edge from `a` to `b`
        // meets the centre line y = `rowY` at x = a.x + (rowY - a.y) * (b.x - a.x) / (b.y - a.y); a tile centre 2x+1 lies
        // west of that point exactly when x is below the value returned here.
        int64_t FirstTileEastOf(const TileCoordsXY& a, const TileCoordsXY& b, int64_t rowY)
        {
            int64_t numerator = a.x * (b.y - a.y) + (rowY - a.y) * (b.x - a.x);
            int64_t denominator = b.y - a.y;
            if (denominator < 0)
            {
                numerator = -numerator;
                denominator = -denominator;
            }
            // Smallest x with (2x + 1) * denominator >= numerator: ceil((numerator - denominator) / (2 * denominator)).
            const int64_t top = numerator - denominator;
            const int64_t bottom = 2 * denominator;
            const int64_t quotient = top >= 0 ? top / bottom : -((-top + bottom - 1) / bottom);
            return top - quotient * bottom == 0 ? quotient : quotient + 1;
        }

        // The sorted thresholds of every edge of the (doubled) ring that crosses the centre line of tile row `y`.
        std::vector<int64_t> RowCrossings(std::span<const TileCoordsXY> doubled, int64_t rowY)
        {
            std::vector<int64_t> crossings;
            for (size_t i = 0; i < doubled.size(); i++)
            {
                const auto& a = doubled[i];
                const auto& b = doubled[(i + 1) % doubled.size()];
                // Vertices sit on even coordinates and the centre line on an odd one, so no vertex is ever on it.
                if ((a.y < rowY) != (b.y < rowY))
                    crossings.push_back(FirstTileEastOf(a, b, rowY));
            }
            std::sort(crossings.begin(), crossings.end());
            return crossings;
        }
    } // namespace

    std::vector<TileCoordsXY> RasterisePolygon(std::span<const TileCoordsXY> ring, int32_t width, int32_t height)
    {
        std::vector<TileCoordsXY> tiles;
        if (ring.size() < 3)
            return tiles;
        std::vector<TileCoordsXY> doubled;
        doubled.reserve(ring.size());
        for (const auto& vertex : ring)
            doubled.emplace_back(vertex.x * 2, vertex.y * 2);

        for (int32_t y = 0; y < height; y++)
        {
            const auto crossings = RowCrossings(doubled, 2 * static_cast<int64_t>(y) + 1);
            // Sorted, the thresholds pair up: tiles from the first of a pair up to the next are inside.
            for (size_t i = 0; i + 1 < crossings.size(); i += 2)
            {
                const int64_t from = std::max<int64_t>(crossings[i], 0);
                const int64_t to = std::min<int64_t>(crossings[i + 1], width);
                for (int64_t x = from; x < to; x++)
                    tiles.emplace_back(static_cast<int32_t>(x), y);
            }
        }
        return tiles;
    }
} // namespace OpenRCT2::Zoo::Layout
