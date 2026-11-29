/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// A staff member's visit into a pen through a gate (D-1409, D-1414, D-2102).

#include "PenVisit.h"

#include "../../GameState.h"
#include "../../entity/Staff.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureMapView.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/AnimalRoute.h"
#include "FootpathRoute.h"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <unordered_set>

namespace OpenRCT2::Zoo::PenVisit
{
    namespace
    {
        constexpr uint8_t kStepMask = 0x07;
        constexpr uint8_t kLoopShift = 3;
        constexpr uint8_t kLoopMask = 0x18;
        constexpr uint8_t kKindShift = 5;
        constexpr uint8_t kKindMask = 0xE0;
        constexpr uint8_t kEdgeMask = 0x03;
        constexpr uint8_t kCounterShift = 2;

        constexpr int32_t kPathStepTolerance = 2;

        constexpr TileCoordsXY kStep[kNumOrthogonalDirections] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };

        // A walking step is two units along the longer axis, so the destination is met exactly only when both distances
        // are even; from an odd offset the staff member steps over it and back for good.
        bool CanArriveExactly(const Staff& staff)
        {
            const auto destination = staff.getDestination();
            return (std::abs(staff.x - destination.x) % 2 == 0) && (std::abs(staff.y - destination.y) % 2 == 0);
        }

        void SetVisit(Staff& staff, Direction edge, uint8_t counter)
        {
            staff.var37 = static_cast<uint8_t>((edge & kEdgeMask) | (counter << kCounterShift));
        }

        // The gate of the pen opening onto the inside tile across the path tile's edge.
        std::optional<ViewEdge> GateOf(const Enclosure& pen, const TileCoordsXY& inside, Direction edge)
        {
            for (const auto& gate : pen.gates)
            {
                const TileCoordsXY pathTile{ gate.pathTile.x, gate.pathTile.y };
                if (gate.edge == edge && pathTile + kStep[edge] == inside)
                    return gate;
            }
            return std::nullopt;
        }

        void HeadForGate(Staff& staff, const ViewEdge& gate)
        {
            SetStep(staff, Step::exiting);
            staff.setDestination(CentreOf({ gate.pathTile.x, gate.pathTile.y }), 0);
        }

        // On arrival at a tile with the pen gone: if fences still ring the staff member, walk to the exit gate
        // (or any gate of the ring if that one is gone) and out; otherwise nothing holds them in.
        void Escape(Staff& staff)
        {
            const auto here = TileOf(staff);
            const EnclosureMapView map;
            // Every wall a keeper cannot walk through bounds the ring, whatever stands inside it.
            auto ring = DetectRegion(map, here, DetectorOptions{ .requireEmptyTiles = false });
            if (!ring.enclosed)
            {
                SetNextTile(staff, here, std::nullopt);
                Release(staff);
                return;
            }
            const auto entry = ExitGate(staff);
            const auto kept = entry.has_value()
                && std::any_of(ring.gates.begin(), ring.gates.end(), [&](const ViewEdge& g) { return g == *entry; });
            if (!kept)
            {
                if (ring.gates.empty())
                {
                    PlaceOnNearestPath(staff);
                    return;
                }
                SetExitGate(staff, ring.gates.front());
            }
            const auto gate = *ExitGate(staff);
            const auto inside = InsideOf(gate);
            if (inside == here)
            {
                HeadForGate(staff, gate);
                return;
            }
            const Enclosure walls{ .tiles = std::move(ring.tiles) };
            const auto direction = NextStepToward(walls, map, here, inside, WaterAccess::dry);
            if (!direction.has_value())
            {
                PlaceOnNearestPath(staff);
                return;
            }
            SetStep(staff, Step::escaping);
            const auto next = here + kStep[*direction];
            SetNextTile(staff, next, std::nullopt);
            staff.setDestination(CentreOf(next), 0);
        }

        void UpdateWalking(Staff& staff, const Task& task)
        {
            const auto edge = GateEdge(staff);
            if (auto loc = staff.updateAction(); loc.has_value())
            {
                staff.moveTo({ *loc, WalkingZ(*loc) });
                return;
            }
            const auto here = TileOf(staff);
            const auto* pen = PenAt(here);
            if (pen == nullptr)
            {
                Escape(staff);
                return;
            }
            if (const auto facing = task.workHere(staff, *pen, here); facing.has_value())
            {
                staff.orientation = (*facing & 3) << 3;
                PlayWorkAnimation(staff, task.workAction);
                SetStep(staff, Step::working, 1);
                return;
            }
            const auto goal = task.goal(staff, *pen, here);
            const auto exitGate = ExitGate(staff);
            if (!exitGate.has_value() || !GateOf(*pen, InsideOf(*exitGate), edge).has_value())
            {
                // The gate went (a fence moved): find another way out.
                Escape(staff);
                return;
            }
            const auto inside = InsideOf(*exitGate);
            const auto target = goal.value_or(inside);
            if (target == here)
            {
                // At the gate with nothing left to do (or nothing reachable): out.
                HeadForGate(staff, *exitGate);
                return;
            }
            const EnclosureMapView map;
            auto direction = NextStepToward(*pen, map, here, target, WaterAccess::dry);
            if (!direction.has_value() && goal.has_value())
            {
                // The goal can't be reached from here: give up on the rest and leave.
                task.giveUp(staff);
                direction = NextStepToward(*pen, map, here, inside, WaterAccess::dry);
            }
            if (!direction.has_value())
            {
                Escape(staff);
                return;
            }
            const auto next = here + kStep[*direction];
            SetNextTile(staff, next, std::nullopt);
            staff.setDestination(CentreOf(next), 0);
        }

        void UpdateWorking(Staff& staff, const Task& task)
        {
            if (!staff.isActionWalking())
            {
                staff.updateAction();
                staff.invalidate();
                return;
            }
            if (LoopsOf(staff) < task.workLoops)
            {
                PlayWorkAnimation(staff, task.workAction);
                SetStep(staff, Step::working, LoopsOf(staff) + 1);
                return;
            }
            task.finishWork(staff, TileOf(staff));
            SetStep(staff, Step::walking);
        }
    } // namespace

    Step StepOf(const Staff& staff)
    {
        return static_cast<Step>(staff.subState & kStepMask);
    }

    uint8_t LoopsOf(const Staff& staff)
    {
        return (staff.subState & kLoopMask) >> kLoopShift;
    }

    TaskKind KindOf(const Staff& staff)
    {
        return static_cast<TaskKind>((staff.subState & kKindMask) >> kKindShift);
    }

    void SetStep(Staff& staff, Step step, uint8_t loops)
    {
        staff.subState = static_cast<uint8_t>(
            (staff.subState & kKindMask) | EnumValue(step) | ((loops << kLoopShift) & kLoopMask));
    }

    Direction GateEdge(const Staff& staff)
    {
        return staff.var37 & kEdgeMask;
    }

    uint8_t Counter(const Staff& staff)
    {
        return staff.var37 >> kCounterShift;
    }

    void SetCounter(Staff& staff, uint8_t counter)
    {
        SetVisit(staff, GateEdge(staff), counter);
    }

    TileCoordsXY TileOf(const Staff& staff)
    {
        return TileCoordsXY{ CoordsXY{ staff.x, staff.y } };
    }

    CoordsXY CentreOf(const TileCoordsXY& tile)
    {
        return tile.toCoordsXY().toTileCentre();
    }

    void SetNextTile(Staff& staff, const TileCoordsXY& tile, std::optional<int32_t> pathZ)
    {
        const auto z = pathZ.value_or(WalkingZ(CentreOf(tile)));
        staff.nextLoc = { tile.toCoordsXY(), z };
        staff.setNextFlags(0, false, !pathZ.has_value());
    }

    int32_t CrossingZ(const CoordsXY& at, const TileCoordsXY& pathTile, int32_t pathZ, const TileCoordsXY& inside)
    {
        const auto from = CentreOf(pathTile);
        const auto across = std::min<int32_t>(std::abs(at.x - from.x) + std::abs(at.y - from.y), kCoordsXYStep);
        const auto insideZ = WalkingZ(CentreOf(inside));
        return pathZ + (insideZ - pathZ) * across / kCoordsXYStep;
    }

    const Enclosure* PenAt(const TileCoordsXY& tile)
    {
        const auto& zoo = GetZooState(getGameState());
        const auto id = zoo.enclosures.findByTile(tile);
        return id.has_value() ? zoo.enclosures.get(*id) : nullptr;
    }

    // pathfindGoal holds the gate the visit will leave by: its path tile (z in height units) and edge. Set on
    // entry, so the way out does not depend on the pen still being registered.
    void SetExitGate(Staff& staff, const ViewEdge& gate)
    {
        staff.pathfindGoal = { gate.pathTile.x, gate.pathTile.y, gate.pathTile.z, gate.edge };
        SetVisit(staff, gate.edge, Counter(staff));
    }

    std::optional<ViewEdge> ExitGate(const Staff& staff)
    {
        const auto& goal = staff.pathfindGoal;
        if (goal.isNull() || goal.direction == kInvalidDirection)
            return std::nullopt;
        return ViewEdge{ { goal.x, goal.y, goal.z }, static_cast<Direction>(goal.direction & kEdgeMask) };
    }

    TileCoordsXY InsideOf(const ViewEdge& gate)
    {
        return TileCoordsXY{ gate.pathTile.x, gate.pathTile.y } + kStep[gate.edge];
    }

    bool GateOpensOnWater(const ViewEdge& gate)
    {
        return IsFlooded(InsideOf(gate));
    }

    bool GateOpensOnWater(const ViewEdge& gate, const IEnclosureMapView& map)
    {
        return map.contents(InsideOf(gate)).waterDepth > 0;
    }

    void PlayWorkAnimation(Staff& staff, PeepActionType action)
    {
        staff.action = action;
        staff.animationFrameNum = 0;
        staff.animationImageIdOffset = 0;
        staff.updateCurrentAnimationType();
    }

    void Release(Staff& staff)
    {
        staff.resetPathfindGoal();
        staff.stateReset();
    }

    // No way out on foot: put the staff member on the nearest footpath, by tile distance through the map
    // (walls ignored). The only place a visit jumps; without any path, off-path wandering.
    void PlaceOnNearestPath(Staff& staff)
    {
        const EnclosureMapView map;
        const auto start = TileOf(staff);
        std::deque<TileCoordsXY> frontier{ start };
        std::unordered_set<int32_t> seen{ (start.y << 16) | start.x };
        while (!frontier.empty())
        {
            const auto tile = frontier.front();
            frontier.pop_front();
            if (const auto pathZ = map.contents(tile).lowestPathZ; pathZ.has_value())
            {
                staff.moveTo({ CentreOf(tile), *pathZ });
                SetNextTile(staff, tile, *pathZ);
                Release(staff);
                return;
            }
            for (const auto& step : kStep)
            {
                const auto next = tile + step;
                if (map.isValid(next) && seen.insert((next.y << 16) | next.x).second)
                    frontier.push_back(next);
            }
        }
        SetNextTile(staff, start, std::nullopt);
        Release(staff);
    }

    bool EscapeIfWalledIn(Staff& staff, TaskKind kind)
    {
        const auto here = TileOf(staff);
        // A pen is the cheap test; the ring flood below only runs for a staff member standing in one.
        if (PenAt(here) == nullptr)
            return false;
        const EnclosureMapView map;
        if (!DetectRegion(map, here, DetectorOptions{ .requireEmptyTiles = false }).enclosed)
            return false;
        Begin(staff, kind, Step::escaping);
        staff.resetPathfindGoal();
        SetNextTile(staff, here, std::nullopt);
        staff.setDestination(CentreOf(here), 0);
        return true;
    }

    bool HeadToward(Staff& staff, const TileCoordsXYZ& here, const TileCoordsXYZ& goal)
    {
        // The shortest footpath route, searched afresh on every tile (M29c): the core pathfinder's eight-junction horizon
        // left keepers circling the wrong side of a wall of pens.
        const auto reached = FootpathRoute::Search(
            { goal }, [&here](const FootpathRoute::Reached& at) { return at.node == here; }, FootpathRoute::StaffStepsInto);
        if (!reached.has_value() || reached->cameFrom == kInvalidDirection)
        {
            // No route (path edited, or the goal is on another level): wander and retry from the next tile.
            staff.resetPathfindGoal();
            return staff.doMiscPathFinding();
        }
        // The goal says where this staff member is heading, as the core pathfinder kept it: other keepers read it as a
        // claim (KeeperClaims, D-3521, D-3525).
        staff.pathfindGoal = { goal, 0 };
        StepToward(staff, DirectionReverse(reached->cameFrom));
        return false;
    }

    void StepToward(Staff& staff, Direction direction)
    {
        staff.peepDirection = direction;
        const auto nextTileCentre = CoordsXY{ staff.nextLoc } + CoordsDirectionDelta[direction] + CoordsXY{ 16, 16 };
        staff.setDestination(nextTileCentre, kPathStepTolerance);
    }

    bool GoInBy(Staff& staff, const TileCoordsXYZ& here, const ViewEdge& gate, TaskKind kind)
    {
        if (gate.pathTile != here)
            return HeadToward(staff, here, gate.pathTile);
        Start(staff, gate, kind);
        return false;
    }

    void Begin(Staff& staff, TaskKind kind, Step step)
    {
        staff.setState(PeepState::tendingEnclosure);
        staff.subState = static_cast<uint8_t>(EnumValue(kind) << kKindShift);
        SetStep(staff, step);
        SetVisit(staff, 0, 0);
    }

    void Start(Staff& staff, const ViewEdge& gate, TaskKind kind)
    {
        staff.setState(PeepState::tendingEnclosure);
        staff.subState = static_cast<uint8_t>(EnumValue(kind) << kKindShift);
        SetStep(staff, Step::entering);
        SetVisit(staff, gate.edge, 0);
        SetExitGate(staff, gate);
        const TileCoordsXY pathTile{ gate.pathTile.x, gate.pathTile.y };
        staff.nextLoc = { pathTile.toCoordsXY(), gate.pathTile.z * kCoordsZStep };
        staff.setDestination(CentreOf(pathTile + kStep[gate.edge]), 0);
    }

    void Update(Staff& staff, const Task& task)
    {
        staff.staffMowingTimeout = 0;
        const auto step = StepOf(staff);
        // A leg that can no longer be met exactly meets kLegTolerance instead, whatever the destination was saved with;
        // a leg that can is left exactly as it was, so parks that never stepped off the line play the same (D-3523).
        if (step == Step::entering || step == Step::walking || step == Step::escaping || step == Step::exiting)
            staff.destinationTolerance = CanArriveExactly(staff) ? 0 : kLegTolerance;
        switch (step)
        {
            case Step::entering:
            {
                const TileCoordsXY pathTile{ staff.nextLoc };
                const auto inside = pathTile + kStep[GateEdge(staff)];
                if (auto loc = staff.updateAction(); loc.has_value())
                {
                    staff.moveTo({ *loc, CrossingZ(*loc, pathTile, staff.nextLoc.z, inside) });
                    return;
                }
                SetNextTile(staff, inside, std::nullopt);
                SetStep(staff, Step::walking);
                return;
            }
            case Step::walking:
                UpdateWalking(staff, task);
                return;
            case Step::working:
                UpdateWorking(staff, task);
                return;
            case Step::escaping:
            {
                if (auto loc = staff.updateAction(); loc.has_value())
                {
                    staff.moveTo({ *loc, WalkingZ(*loc) });
                    return;
                }
                Escape(staff);
                return;
            }
            case Step::exiting:
            {
                // Crossing a gate the staff member already stands at: finish it whatever the pen does now.
                const auto gate = ExitGate(staff);
                if (!gate.has_value())
                {
                    PlaceOnNearestPath(staff);
                    return;
                }
                const TileCoordsXY pathTile{ gate->pathTile.x, gate->pathTile.y };
                const auto pathZ = gate->pathTile.z * kCoordsZStep;
                if (auto loc = staff.updateAction(); loc.has_value())
                {
                    staff.moveTo({ *loc, CrossingZ(*loc, pathTile, pathZ, TileCoordsXY{ staff.nextLoc }) });
                    return;
                }
                SetNextTile(staff, pathTile, pathZ);
                Release(staff);
                return;
            }
            case Step::task5:
            case Step::task6:
            case Step::task7:
                if (task.updateOwnStep)
                {
                    task.updateOwnStep(staff);
                    return;
                }
                // A task without steps of its own (a corrupt or foreign state): walk out.
                Escape(staff);
                return;
        }
    }
} // namespace OpenRCT2::Zoo::PenVisit
