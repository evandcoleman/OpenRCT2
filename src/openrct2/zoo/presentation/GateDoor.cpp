/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "GateDoor.h"

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Staff.h"
#include "../ZooState.h"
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
        // Wall animation frames 2..5 paint the 15, 30, 60 and 90 degree swings (D-2418); frame 0 is shut.
        constexpr uint8_t kFirstSwingFrame = 2;
        // The door table's backwards half (Paint.Wall.cpp): the leaf swings into the wall's own tile (D-2417).
        constexpr uint8_t kInwardSwing = 1 << 4;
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
        if (level == kShut)
            return 0;
        return static_cast<uint8_t>((kFirstSwingFrame + std::min<uint8_t>(level, kOpen) - 1) | kInwardSwing);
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

    namespace
    {
        // Calls `visit` with the committed position of everything that can open a gate. Allocates nothing.
        template<typename Visit>
        void ForEachCrossingActor(Visit&& visit)
        {
            for (auto* staff : EntityList<Staff>())
            {
                const bool isVisitor = staff->assignedStaffType == StaffType::zookeeper
                    || staff->assignedStaffType == StaffType::vet;
                if (isVisitor && staff->state == PeepState::tendingEnclosure && staff->x != kLocationNull)
                    visit(CoordsXY{ staff->x, staff->y });
            }
            for (auto* animal : EntityList<Animal>())
            {
                if (animal->state == AnimalState::led && animal->x != kLocationNull)
                    visit(CoordsXY{ animal->x, animal->y });
            }
        }

        // The tile across the wall's edge from `tile`: direction 0 is the west edge, then south, east and north, as
        // the walls and the enclosure detector number them.
        TileCoordsXY Across(const TileCoordsXY& tile, uint8_t direction)
        {
            switch (direction & 3)
            {
                case 0:
                    return { tile.x - 1, tile.y };
                case 1:
                    return { tile.x, tile.y + 1 };
                case 2:
                    return { tile.x + 1, tile.y };
                default:
                    return { tile.x, tile.y - 1 };
            }
        }
    } // namespace

    bool IsPenGate(const CoordsXY& tile, uint8_t direction)
    {
        const TileCoordsXY wallTile{ tile };
        const auto across = Across(wallTile, direction);
        const auto acrossEdge = static_cast<uint8_t>((direction + 2) & 3);
        // A gate is recorded as the path tile outside and the edge of it facing the pen; the wall stands on either
        // side of that edge.
        for (const auto& enclosure : GetZooState(getGameState()).enclosures.all())
        {
            for (const auto& gate : enclosure.gates)
            {
                const TileCoordsXY pathTile{ gate.pathTile.x, gate.pathTile.y };
                if ((pathTile == wallTile && gate.edge == (direction & 3)) || (pathTile == across && gate.edge == acrossEdge))
                    return true;
            }
        }
        return false;
    }

    std::vector<CoordsXY> CrossingActors()
    {
        std::vector<CoordsXY> actors;
        ForEachCrossingActor([&](const CoordsXY& position) { actors.push_back(position); });
        return actors;
    }

    // Called from paint workers and from the hit-test paint. The reads of the zoo state and the entity lists are safe
    // there only because the simulation never ticks while a paint runs: the world is painted between ticks, never
    // during one. Answers only for a pen gate the zoo knows, and only while someone is within reach of it; every other
    // door (a ride vehicle's scenery door, a shut gate) keeps the frame and backwards bit saved on its element.
    std::optional<uint8_t> PaintFrame(const CoordsXY& tile, uint8_t direction)
    {
        if (!IsPenGate(tile, direction))
            return std::nullopt;
        const auto centre = EdgeCentre(tile, direction);
        auto nearest = std::numeric_limits<double>::max();
        ForEachCrossingActor([&](const CoordsXY& position) {
            nearest = std::min(nearest, std::hypot(static_cast<double>(position.x - centre.x), static_cast<double>(position.y - centre.y)));
        });
        const auto level = LevelAt(nearest);
        if (level == kShut)
            return std::nullopt;
        return AnimationFrame(level);
    }
} // namespace OpenRCT2::Zoo::GateDoor
