/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../entity/Peep.h"
#include "../../world/Location.hpp"
#include "../enclosure/IEnclosureMapView.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace OpenRCT2
{
    struct Staff;
}

namespace OpenRCT2::Zoo
{
    struct Enclosure;
    struct ViewEdge;

    /**
     * A staff member's visit into a pen through a gate (M11, D-2102), shared by every in-pen task: the keeper's
     * cleaning (D-1409) and refilling, and the vet's treatment. It owns PeepState::tendingEnclosure's walking:
     * entering (path tile to the first tile inside, z interpolated across the gate), walking tile to tile inside
     * the pen, working (an animation played a number of times), exiting the way it came, and escaping when the pen
     * or its gate goes mid-visit (D-1414). The task only says where to go and what to do there.
     *
     * Staff fields while visiting: subState holds the step (bits 0-2), the work loops played (bits 3-4) and the
     * task (bits 5-7); var37 the gate edge (bits 0-1) and a per-task counter (bits 2-7); pathfindGoal the gate it
     * leaves by.
     */
    namespace PenVisit
    {
        // How close a leg of a visit must get to its tile centre when it cannot be met exactly. A walking step is two
        // units, so from a position one unit off the centre line an exact arrival (tolerance 0) can never be met: a staff
        // member who reached a path tile within the pathfinder's tolerance, or a feeding spot's, stepped back and forth
        // there for good (D-3523). Two is the most a two-unit step can miss by on both axes together.
        inline constexpr int32_t kLegTolerance = 2;

        enum class Step : uint8_t
        {
            entering, // path tile -> first tile inside, through the gate
            walking,  // tile to tile toward the task's goal, or the gate when done
            working,  // the task's animation over its tile
            exiting,  // first tile inside -> path tile, through the gate
            escaping, // pen gone mid-visit, still walled in: tile to tile toward a gate (D-1414)
            // Steps 5-7 are free for a task's own steps outside a pen (the keeper's recapture).
            task5,
            task6,
            task7,
        };

        // Which task a visit belongs to. Clean is 0, so a visit saved before M11 stays a cleaning visit.
        enum class TaskKind : uint8_t
        {
            clean,
            refill,
            treat,
            recapture,
        };

        struct Task
        {
            PeepActionType workAction{ PeepActionType::staffWatering };
            uint8_t workLoops{ 2 };
            // Arrived at `here` while walking: the facing to start working with, or nullopt to walk on.
            std::function<std::optional<Direction>(Staff&, const Enclosure& pen, const TileCoordsXY& here)> workHere;
            // The tile to walk to next, or nullopt to head for the gate and out.
            std::function<std::optional<TileCoordsXY>(Staff&, const Enclosure& pen, const TileCoordsXY& here)> goal;
            // The goal cannot be reached from here: the task drops its remaining work.
            std::function<void(Staff&)> giveUp;
            // The work animation has played `workLoops` times over `here`.
            std::function<void(Staff&, const TileCoordsXY& here)> finishWork;
            // One tick of a task's own step (task5-7). Without it those steps walk out.
            std::function<void(Staff&)> updateOwnStep;
        };

        [[nodiscard]] Step StepOf(const Staff& staff);
        [[nodiscard]] uint8_t LoopsOf(const Staff& staff);
        [[nodiscard]] TaskKind KindOf(const Staff& staff);
        // Keeps the task.
        void SetStep(Staff& staff, Step step, uint8_t loops = 0);
        [[nodiscard]] Direction GateEdge(const Staff& staff);
        [[nodiscard]] uint8_t Counter(const Staff& staff);
        void SetCounter(Staff& staff, uint8_t counter);

        // Into PeepState::tendingEnclosure at the gate's path tile, about to step through it.
        void Start(Staff& staff, const ViewEdge& gate, TaskKind kind);
        // Into PeepState::tendingEnclosure on one of the task's own steps (task5-7), counter 0, no gate yet.
        void Begin(Staff& staff, TaskKind kind, Step step);
        // Staff::doPathFinding helpers for any staff type that visits pens (false: a new destination was set).
        // One footpath step from `here` toward `goal`; with no route, wanders.
        bool HeadToward(Staff& staff, const TileCoordsXYZ& here, const TileCoordsXYZ& goal);
        // One footpath step in `direction` from the staff member's next tile: a route the caller worked out itself.
        void StepToward(Staff& staff, Direction direction);
        // To the gate's path tile, then in for `kind`.
        bool GoInBy(Staff& staff, const TileCoordsXYZ& here, const ViewEdge& gate, TaskKind kind);
        // One tick of the visit's own steps (0-4).
        void Update(Staff& staff, const Task& task);

        [[nodiscard]] TileCoordsXY TileOf(const Staff& staff);
        [[nodiscard]] CoordsXY CentreOf(const TileCoordsXY& tile);
        // The staff member's next tile: the ground of `tile`, or the path at `pathZ`.
        void SetNextTile(Staff& staff, const TileCoordsXY& tile, std::optional<int32_t> pathZ);
        // Ground height along a gate crossing: from the path's height to the ground inside, in proportion to how far
        // across the 32-unit step `at` is, so there is no jump.
        [[nodiscard]] int32_t CrossingZ(const CoordsXY& at, const TileCoordsXY& pathTile, int32_t pathZ, const TileCoordsXY& inside);
        // The pen holding `tile`, or null.
        [[nodiscard]] const Enclosure* PenAt(const TileCoordsXY& tile);

        // The gate opens onto a flooded tile: a staff member cannot go in without standing in the water (D-3590).
        [[nodiscard]] bool GateOpensOnWater(const ViewEdge& gate);
        // The same read through `map`, for callers that are handed the map they work on.
        [[nodiscard]] bool GateOpensOnWater(const ViewEdge& gate, const IEnclosureMapView& map);
        // The gate the visit leaves by (pathfindGoal), and the tile inside it.
        void SetExitGate(Staff& staff, const ViewEdge& gate);
        [[nodiscard]] std::optional<ViewEdge> ExitGate(const Staff& staff);
        [[nodiscard]] TileCoordsXY InsideOf(const ViewEdge& gate);
        // Starts the work animation (the caller sets the facing first).
        void PlayWorkAnimation(Staff& staff, PeepActionType action);
        // Back to the staff type's normal duties on the path.
        void Release(Staff& staff);
        // A staff member off the path inside a fence ring (dropped there, or fenced around) has no visit to walk out
        // of: starts the escaping step toward the ring's gate and returns true. False when no fence ring holds them,
        // so ordinary off-path wandering carries on (D-3520). `kind` is the staff type's own, so its update runs the step.
        [[nodiscard]] bool EscapeIfWalledIn(Staff& staff, TaskKind kind);
        // No way out on foot: onto the nearest footpath (walls ignored) and released. The only place a visit jumps.
        void PlaceOnNearestPath(Staff& staff);
    } // namespace PenVisit
} // namespace OpenRCT2::Zoo
