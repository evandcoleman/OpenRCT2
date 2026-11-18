/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "GateDoor.h"

#include "../../entity/EntityList.h"
#include "../../entity/Staff.h"
#include "../entity/Animal.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace OpenRCT2::Zoo::GateDoor
{
    namespace
    {
        // The swing steps between shut and open: one per `kBandWidth` units of distance.
        constexpr double kBandWidth = static_cast<double>(kClosedAtDistance - kOpenWithin) / (kOpen - 1);
        constexpr int32_t kTileSize = 32;
        constexpr int32_t kHalfTile = kTileSize / 2;
        // Wall animation frames 2..5 paint the 20, 45, 70 and 90 degree swings; frame 0 is shut.
        constexpr uint8_t kFirstSwingFrame = 2;
    } // namespace

    uint8_t LevelAt(double distance)
    {
        if (distance >= kClosedAtDistance)
            return kShut;
        if (distance <= kOpenWithin)
            return kOpen;
        // (4, 16): level 3 nearest the gate, level 1 farthest, in equal bands.
        const auto band = static_cast<int32_t>(std::ceil((distance - kOpenWithin) / kBandWidth));
        return static_cast<uint8_t>(std::clamp(kOpen - band, 1, kOpen - 1));
    }

    uint8_t AnimationFrame(uint8_t level)
    {
        return level == kShut ? uint8_t{ 0 } : static_cast<uint8_t>(kFirstSwingFrame + std::min<uint8_t>(level, kOpen) - 1);
    }

    CoordsXY EdgeCentre(const CoordsXY& tile, uint8_t direction)
    {
        switch (direction & 3)
        {
            case 0:
                return { tile.x, tile.y + kHalfTile };
            case 1:
                return { tile.x + kHalfTile, tile.y + kTileSize };
            case 2:
                return { tile.x + kTileSize, tile.y + kHalfTile };
            default:
                return { tile.x + kHalfTile, tile.y };
        }
    }

    uint8_t LevelFor(const CoordsXY& tile, uint8_t direction, std::span<const CoordsXY> actors)
    {
        const auto centre = EdgeCentre(tile, direction);
        auto nearest = std::numeric_limits<double>::max();
        for (const auto& actor : actors)
            nearest = std::min(nearest, std::hypot(static_cast<double>(actor.x - centre.x), static_cast<double>(actor.y - centre.y)));
        return LevelAt(nearest);
    }

    std::vector<CoordsXY> CrossingActors()
    {
        std::vector<CoordsXY> actors;
        for (auto* staff : EntityList<Staff>())
        {
            const bool isVisitor = staff->assignedStaffType == StaffType::zookeeper || staff->assignedStaffType == StaffType::vet;
            if (isVisitor && staff->state == PeepState::tendingEnclosure && staff->x != kLocationNull)
                actors.push_back({ staff->x, staff->y });
        }
        for (auto* animal : EntityList<Animal>())
        {
            if (animal->state == AnimalState::led && animal->x != kLocationNull)
                actors.push_back({ animal->x, animal->y });
        }
        return actors;
    }

    std::optional<uint8_t> PaintFrame(const CoordsXY& tile, uint8_t direction)
    {
        const auto actors = CrossingActors();
        return AnimationFrame(LevelFor(tile, direction, actors));
    }
} // namespace OpenRCT2::Zoo::GateDoor
