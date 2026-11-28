/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <map>
#include <algorithm>
#include <openrct2/zoo/enclosure/IEnclosureMapView.h>
#include <openrct2/zoo/enclosure/TrackClearance.h>
#include <set>
#include <utility>

namespace OpenRCT2::ZooTest
{
    // Directions as the game uses them: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
    constexpr Direction kWest = 0;
    constexpr Direction kNorth = 1;
    constexpr Direction kEast = 2;
    constexpr Direction kSouth = 3;

    constexpr int32_t kFakeGroundZ = 14 * kCoordsZStep; // land height 14, as ScriptedParkBuilder::flatLand(14)
    constexpr int32_t kFakeFenceHeight = 2 * kCoordsZStep;
    constexpr int32_t kFakeEdgeRaise = 2 * kCoordsZStep; // one land step, as a raised tile edge

    /**
     * In-memory grid for detector tests. Every tile in [0, width) x [0, height) is valid,
     * owned and flat at kFakeGroundZ unless changed.
     */
    class FakeEnclosureMapView final : public Zoo::IEnclosureMapView
    {
    public:
        FakeEnclosureMapView(int32_t width, int32_t height)
            : _width(width)
            , _height(height)
        {
        }

        // Like WallPlaceAction at ground level: on a raised edge the wall starts at the edge top.
        FakeEnclosureMapView& wall(
            const TileCoordsXY& tile, Direction edge, int32_t baseOffset = 0, uint8_t strength = 1, bool isDoor = false,
            Zoo::BarrierClass barrierClass = Zoo::BarrierClass::fence)
        {
            const auto base = edgeTopZ(tile, edge) + baseOffset;
            _walls[key(tile)].push_back({ edge, base, base + kFakeFenceHeight, strength, isDoor, barrierClass });
            return *this;
        }

        // A gate (door wall) of the given strength, replacing whatever walls the tile had.
        FakeEnclosureMapView& gate(const TileCoordsXY& tile, Direction edge, uint8_t strength = 3)
        {
            return clearWalls(tile).wall(tile, edge, 0, strength, true);
        }

        FakeEnclosureMapView& clearWalls(const TileCoordsXY& tile)
        {
            _walls.erase(key(tile));
            return *this;
        }

        // Walls on the outer edges of the inclusive rectangle [lo, hi], stored on the inside tiles.
        FakeEnclosureMapView& fenceRect(
            const TileCoordsXY& lo, const TileCoordsXY& hi, uint8_t strength = 1,
            Zoo::BarrierClass barrierClass = Zoo::BarrierClass::fence)
        {
            for (int32_t y = lo.y; y <= hi.y; y++)
            {
                wall({ lo.x, y }, kWest, 0, strength, false, barrierClass);
                wall({ hi.x, y }, kEast, 0, strength, false, barrierClass);
            }
            for (int32_t x = lo.x; x <= hi.x; x++)
            {
                wall({ x, lo.y }, kSouth, 0, strength, false, barrierClass);
                wall({ x, hi.y }, kNorth, 0, strength, false, barrierClass);
            }
            return *this;
        }

        // Raises both corners of the tile's edge by one land step (a slope rising toward it).
        FakeEnclosureMapView& raiseEdge(const TileCoordsXY& tile, Direction edge)
        {
            _raisedEdges.insert({ key(tile), edge });
            return *this;
        }

        // One corner of the tile's edge rises one land step (a sloped edge): its lowest point stays on the surface.
        FakeEnclosureMapView& slopeEdge(const TileCoordsXY& tile, Direction edge)
        {
            _slopedEdges.insert({ key(tile), edge });
            return *this;
        }

        // The tile's surface z (default kFakeGroundZ): a trench or a bank for the moat rules.
        FakeEnclosureMapView& height(const TileCoordsXY& tile, int32_t z)
        {
            _heights[key(tile)] = z;
            return *this;
        }

        FakeEnclosureMapView& path(const TileCoordsXY& tile, int32_t z = kFakeGroundZ)
        {
            _paths[key(tile)] = z;
            return *this;
        }

        FakeEnclosureMapView& track(const TileCoordsXY& tile)
        {
            _tracks.insert(key(tile));
            return *this;
        }

        // A support of overhead track stands here (TileContents::hasFooting).
        FakeEnclosureMapView& footing(const TileCoordsXY& tile)
        {
            _footings.insert(key(tile));
            return *this;
        }

        FakeEnclosureMapView& entrance(const TileCoordsXY& tile)
        {
            _entrances.insert(key(tile));
            return *this;
        }

        FakeEnclosureMapView& largeScenery(const TileCoordsXY& tile)
        {
            _largeScenery.insert(key(tile));
            return *this;
        }

        FakeEnclosureMapView& water(const TileCoordsXY& tile, int32_t depth)
        {
            _waterDepth[key(tile)] = depth;
            return *this;
        }

        FakeEnclosureMapView& unowned(const TileCoordsXY& tile)
        {
            _unowned.insert(key(tile));
            return *this;
        }

        bool isValid(const TileCoordsXY& tile) const override
        {
            return tile.x >= 0 && tile.y >= 0 && tile.x < _width && tile.y < _height;
        }

        bool isInPark(const TileCoordsXY& tile) const override
        {
            return !_unowned.contains(key(tile));
        }

        int32_t surfaceZ(const TileCoordsXY& tile) const override
        {
            const auto it = _heights.find(key(tile));
            return it == _heights.end() ? kFakeGroundZ : it->second;
        }

        int32_t edgeLowZ(const TileCoordsXY& tile, Direction direction) const override
        {
            return surfaceZ(tile) + (_raisedEdges.contains({ key(tile), direction }) ? kFakeEdgeRaise : 0);
        }

        int32_t edgeTopZ(const TileCoordsXY& tile, Direction direction) const override
        {
            return edgeLowZ(tile, direction) + (_slopedEdges.contains({ key(tile), direction }) ? kFakeEdgeRaise : 0);
        }

        Zoo::TileContents contents(const TileCoordsXY& tile) const override
        {
            Zoo::TileContents result;
            if (const auto path = _paths.find(key(tile)); path != _paths.end())
                result.lowestPathZ = path->second;
            result.hasTrack = _tracks.contains(key(tile));
            result.hasFooting = _footings.contains(key(tile));
            result.onFooting = result.hasFooting;
            result.hasEntrance = _entrances.contains(key(tile));
            result.hasLargeScenery = _largeScenery.contains(key(tile));
            const auto water = _waterDepth.find(key(tile));
            result.waterDepth = water == _waterDepth.end() ? 0 : water->second;
            return result;
        }

        // As the game's view: the tallest barrier on the tile or the default standing height, plus headroom.
        int32_t trackClearanceZ(const TileCoordsXY& tile) const override
        {
            int32_t top = 0;
            for (const auto& wall : barriers(tile))
                top = std::max(top, wall.clearanceZ);
            return Zoo::PenClearanceZ(surfaceZ(tile), top, Zoo::kDefaultStandingHeight);
        }

        std::vector<Zoo::BarrierWall> barriers(const TileCoordsXY& tile) const override
        {
            auto it = _walls.find(key(tile));
            return it == _walls.end() ? std::vector<Zoo::BarrierWall>{} : it->second;
        }

    private:
        using Key = std::pair<int32_t, int32_t>;
        static Key key(const TileCoordsXY& tile)
        {
            return { tile.x, tile.y };
        }

        int32_t _width;
        int32_t _height;
        std::map<Key, std::vector<Zoo::BarrierWall>> _walls;
        std::map<Key, int32_t> _paths;
        std::set<Key> _tracks;
        std::set<Key> _footings;
        std::set<Key> _entrances;
        std::set<Key> _unowned;
        std::set<Key> _largeScenery;
        std::map<Key, int32_t> _waterDepth;
        std::map<Key, int32_t> _heights;
        std::set<std::pair<Key, Direction>> _slopedEdges;
        std::set<std::pair<Key, Direction>> _raisedEdges;
    };
} // namespace OpenRCT2::ZooTest
