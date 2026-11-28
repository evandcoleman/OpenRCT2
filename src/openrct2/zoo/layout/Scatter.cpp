/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Scatter.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <set>

namespace OpenRCT2::Zoo::Layout
{
    namespace
    {
        // A local splitmix64: the plan never touches the game's RNG.
        class SplitMix64
        {
        public:
            explicit SplitMix64(uint64_t seed)
                : _state(seed)
            {
            }

            uint64_t next()
            {
                _state += 0x9E3779B97F4A7C15ULL;
                auto z = _state;
                z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
                z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
                return z ^ (z >> 31);
            }

        private:
            uint64_t _state;
        };

        // The draws every tile takes from the generator, eligible or not.
        constexpr int kDrawsPerTile = 4;
        constexpr double kUnitInterval = 1.0 / 9007199254740992.0; // 2^-53

        bool TileBefore(const TileCoordsXY& a, const TileCoordsXY& b)
        {
            return a.y != b.y ? a.y < b.y : a.x < b.x;
        }

        std::vector<TileCoordsXY> RowMajor(std::span<const TileCoordsXY> tiles)
        {
            std::vector<TileCoordsXY> sorted(tiles.begin(), tiles.end());
            std::sort(sorted.begin(), sorted.end(), TileBefore);
            sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
            return sorted;
        }

        // Which tiles of a bounding box are within `margin` of an avoided tile, answered in O(1) from a summed-area table.
        class MarginMask
        {
        public:
            MarginMask(std::span<const TileCoordsXY> region, std::span<const TileCoordsXY> avoid, int32_t margin)
                : _margin(margin)
            {
                if (region.empty() || avoid.empty())
                    return;
                _x0 = _y0 = std::numeric_limits<int32_t>::max();
                int32_t x1 = std::numeric_limits<int32_t>::min();
                int32_t y1 = x1;
                for (const auto& tile : region)
                {
                    _x0 = std::min(_x0, tile.x);
                    _y0 = std::min(_y0, tile.y);
                    x1 = std::max(x1, tile.x);
                    y1 = std::max(y1, tile.y);
                }
                // Room for the margin on every side, so a square window never leaves the table.
                _x0 -= margin;
                _y0 -= margin;
                _width = x1 - _x0 + margin + 1;
                _height = y1 - _y0 + margin + 1;
                _sums.assign(static_cast<size_t>(_width + 1) * static_cast<size_t>(_height + 1), 0);
                std::vector<uint8_t> marks(static_cast<size_t>(_width) * static_cast<size_t>(_height), 0);
                for (const auto& tile : avoid)
                    if (const auto x = tile.x - _x0, y = tile.y - _y0; x >= 0 && y >= 0 && x < _width && y < _height)
                        marks[static_cast<size_t>(y) * static_cast<size_t>(_width) + static_cast<size_t>(x)] = 1;
                for (int32_t y = 0; y < _height; y++)
                    for (int32_t x = 0; x < _width; x++)
                        sum(x + 1, y + 1) = marks[static_cast<size_t>(y) * static_cast<size_t>(_width) + static_cast<size_t>(x)]
                            + sum(x, y + 1) + sum(x + 1, y) - sum(x, y);
            }

            bool isNear(const TileCoordsXY& tile) const
            {
                if (_sums.empty())
                    return false;
                const auto lowX = std::clamp(tile.x - _x0 - _margin, 0, _width);
                const auto lowY = std::clamp(tile.y - _y0 - _margin, 0, _height);
                const auto highX = std::clamp(tile.x - _x0 + _margin + 1, 0, _width);
                const auto highY = std::clamp(tile.y - _y0 + _margin + 1, 0, _height);
                return at(highX, highY) - at(lowX, highY) - at(highX, lowY) + at(lowX, lowY) > 0;
            }

        private:
            int32_t& sum(int32_t x, int32_t y)
            {
                return _sums[static_cast<size_t>(y) * static_cast<size_t>(_width + 1) + static_cast<size_t>(x)];
            }
            int32_t at(int32_t x, int32_t y) const
            {
                return _sums[static_cast<size_t>(y) * static_cast<size_t>(_width + 1) + static_cast<size_t>(x)];
            }

            int32_t _margin;
            int32_t _x0{};
            int32_t _y0{};
            int32_t _width{};
            int32_t _height{};
            std::vector<int32_t> _sums;
        };

        // The object a draw picks among those that can stand on the tile, by weight; none when none can.
        std::optional<size_t> PickObject(std::span<const ScatterObjectSpec> objects, bool isFlat, uint64_t draw)
        {
            const auto canStand = [isFlat](const ScatterObjectSpec& object) { return object.weight > 0 && (isFlat || !object.isFlatOnly); };
            uint64_t total = 0;
            for (const auto& object : objects)
                total += canStand(object) ? object.weight : 0;
            if (total == 0)
                return std::nullopt;
            auto remaining = draw % total;
            for (size_t i = 0; i < objects.size(); i++)
            {
                if (!canStand(objects[i]))
                    continue;
                if (remaining < objects[i].weight)
                    return i;
                remaining -= objects[i].weight;
            }
            return std::nullopt;
        }
    } // namespace

    std::vector<ScatterItem> PlanScatter(const ScatterRequest& request)
    {
        const auto tiles = RowMajor(request.tiles);
        const auto blocked = RowMajor(request.blocked);
        const MarginMask nearAvoided(tiles, request.avoid, request.margin);
        SplitMix64 random(request.seed);

        std::vector<ScatterItem> items;
        for (const auto& tile : tiles)
        {
            uint64_t draws[kDrawsPerTile];
            for (auto& draw : draws)
                draw = random.next();
            const bool isChosen = static_cast<double>(draws[0] >> 11) * kUnitInterval < request.density;
            if (!isChosen || std::binary_search(blocked.begin(), blocked.end(), tile, TileBefore) || nearAvoided.isNear(tile))
                continue;
            const auto object = PickObject(request.objects, request.isFlat(tile), draws[1]);
            if (!object.has_value())
                continue;
            items.push_back({ tile, *object, static_cast<Direction>(draws[2] % 4), static_cast<uint8_t>(draws[3] % 4) });
        }
        return items;
    }
} // namespace OpenRCT2::Zoo::Layout
