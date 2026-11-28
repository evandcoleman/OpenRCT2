/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Footprint.h"

#include <algorithm>
#include <array>
#include <numeric>

namespace OpenRCT2::Zoo::Layout
{
    namespace
    {
        // The tile across each edge (0 = -x, 1 = +y, 2 = +x, 3 = -y).
        constexpr std::array<TileCoordsXY, 4> kEdgeSteps{ TileCoordsXY{ -1, 0 }, TileCoordsXY{ 0, 1 }, TileCoordsXY{ 1, 0 },
                                                          TileCoordsXY{ 0, -1 } };

        // The rectangle's tiles as a grid of "taken" marks, row-major.
        class Grid
        {
        public:
            explicit Grid(const TileRect& rect)
                : _rect(rect)
                , _width(rect.x1 - rect.x0 + 1)
                , _taken(static_cast<size_t>(std::max(0, _width)) * static_cast<size_t>(std::max(0, rect.y1 - rect.y0 + 1)), false)
            {
            }

            bool contains(const TileCoordsXY& tile) const
            {
                return tile.x >= _rect.x0 && tile.x <= _rect.x1 && tile.y >= _rect.y0 && tile.y <= _rect.y1;
            }

            bool isFree(const TileCoordsXY& tile) const
            {
                return contains(tile) && !_taken[indexOf(tile)];
            }

            void take(const TileCoordsXY& tile)
            {
                if (contains(tile))
                    _taken[indexOf(tile)] = true;
            }

        private:
            size_t indexOf(const TileCoordsXY& tile) const
            {
                return static_cast<size_t>(tile.y - _rect.y0) * static_cast<size_t>(_width) + static_cast<size_t>(tile.x - _rect.x0);
            }

            TileRect _rect;
            int32_t _width;
            std::vector<bool> _taken;
        };

        // A shape's tiles turned by `facing` the way the game turns a large scenery piece, still relative to its origin.
        FootprintShape Turned(const FootprintShape& shape, Direction facing)
        {
            FootprintShape turned;
            turned.reserve(shape.size());
            for (const auto& offset : shape)
            {
                const auto rotated = CoordsXY{ offset.x, offset.y }.rotate(facing);
                turned.emplace_back(static_cast<int32_t>(rotated.x), static_cast<int32_t>(rotated.y));
            }
            return turned;
        }

        // Piece indices, the pieces with the most tiles first; equal sizes keep their order.
        std::vector<size_t> LargestFirst(std::span<const FootprintShape> pieces)
        {
            std::vector<size_t> order(pieces.size());
            std::iota(order.begin(), order.end(), size_t{ 0 });
            std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return pieces[a].size() > pieces[b].size(); });
            return order;
        }

        bool Fits(const Grid& grid, const TileCoordsXY& origin, const FootprintShape& turned)
        {
            return !turned.empty()
                && std::all_of(turned.begin(), turned.end(), [&](const TileCoordsXY& offset) {
                       return grid.isFree({ origin.x + offset.x, origin.y + offset.y });
                   });
        }

        std::vector<FootprintWall> OuterWalls(const TileRect& rect, const std::vector<TileCoordsXY>& leftover)
        {
            const Grid bounds(rect);
            std::vector<FootprintWall> walls;
            for (const auto& tile : leftover)
                for (Direction edge = 0; edge < kEdgeSteps.size(); edge++)
                    if (!bounds.contains({ tile.x + kEdgeSteps[edge].x, tile.y + kEdgeSteps[edge].y }))
                        walls.push_back({ tile, edge });
            return walls;
        }
    } // namespace

    FootprintPlan PlanFootprint(
        const TileRect& rect, std::span<const TileCoordsXY> carved, std::span<const FootprintShape> pieces, Direction facing)
    {
        Grid grid(rect);
        for (const auto& tile : carved)
            grid.take(tile);
        std::vector<FootprintShape> turned;
        for (const auto& piece : pieces)
            turned.push_back(Turned(piece, facing));
        const auto order = LargestFirst(pieces);

        FootprintPlan plan;
        for (int32_t y = rect.y0; y <= rect.y1; y++)
        {
            for (int32_t x = rect.x0; x <= rect.x1; x++)
            {
                const TileCoordsXY origin{ x, y };
                if (!grid.isFree(origin))
                    continue;
                const auto piece = std::find_if(order.begin(), order.end(), [&](size_t i) { return Fits(grid, origin, turned[i]); });
                if (piece == order.end())
                    continue;
                for (const auto& offset : turned[*piece])
                    grid.take({ x + offset.x, y + offset.y });
                plan.pieces.push_back({ origin, *piece });
            }
        }
        // A piece turned past its origin can cover a tile the scan had already passed, so what is left is read last.
        for (int32_t y = rect.y0; y <= rect.y1; y++)
            for (int32_t x = rect.x0; x <= rect.x1; x++)
                if (grid.isFree({ x, y }))
                    plan.leftover.emplace_back(x, y);
        plan.walls = OuterWalls(rect, plan.leftover);
        return plan;
    }
} // namespace OpenRCT2::Zoo::Layout
