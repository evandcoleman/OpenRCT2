/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../world/Location.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace OpenRCT2::Zoo::GateDoor
{
    /**
     * The pen gate's door swing (M13, D-2302), presentation only. How far the door is open is a pure function of how
     * near the nearest crossing actor is to the gate: no tile animation flag, no stored state, nothing saved. The
     * actors are the staff and animals that go through a gate: a zookeeper or vet in a pen visit, and an escapee
     * being led home. Their committed positions move continuously, so the door opens and shuts without a jump.
     *
     * A visit starts on the path tile's centre and crosses the gate edge halfway to the first tile inside, so the
     * door is shut at both tile centres and wide open in between.
     */

    // The door is shut at or beyond this many world units from the gate's centre, and open within kOpenWithin.
    constexpr int32_t kClosedAtDistance = 16;
    constexpr int32_t kOpenWithin = 4;
    // Levels: 0 shut, 1..3 the 15, 30 and 60 degree swings, 4 open at 90 degrees (fence_gate.py, D-2418).
    constexpr uint8_t kShut = 0;
    constexpr uint8_t kOpen = 4;

    // The door level for an actor `distance` units from the gate's centre (never negative).
    [[nodiscard]] uint8_t LevelAt(double distance);
    // The wall's animation frame that paints `level` (Paint.Wall.cpp's DirectionToDoorImageOffset): frame 0 is shut,
    // frames 2..5 the four swing steps, with the backwards bit (1 << 4) so the leaf swings into the wall's own tile,
    // whose ground is painted before the wall; swung into the neighbouring tile, it was covered by that tile's ground
    // wherever that tile is painted later (D-2417).
    [[nodiscard]] uint8_t AnimationFrame(uint8_t level);
    // The middle of a wall's edge: the tile at `tile` (world units, tile origin) and the wall's direction 0..3.
    [[nodiscard]] CoordsXY EdgeCentre(const CoordsXY& tile, uint8_t direction);
    // The level for the door at `tile`/`direction` given every crossing actor; the nearest one decides.
    [[nodiscard]] uint8_t LevelFor(const CoordsXY& tile, uint8_t direction, std::span<const CoordsXY> actors);
    // Committed positions of everything that can open a gate, in the current game state.
    [[nodiscard]] std::vector<CoordsXY> CrossingActors();
    // Whether the wall on `tile` (world units, tile origin) facing `direction` stands on an edge the zoo knows as a pen
    // gate (an enclosure's gate), whichever side of the edge the wall is on.
    [[nodiscard]] bool IsPenGate(const CoordsXY& tile, uint8_t direction);
    // The paint seam (Paint.Wall.h): the frame a pen gate's door is painted with, from the live game state. nullopt for
    // every other door and for a gate nobody is crossing, so those keep the frame saved on the element (D-2321).
    [[nodiscard]] std::optional<uint8_t> PaintFrame(const CoordsXY& tile, uint8_t direction);
} // namespace OpenRCT2::Zoo::GateDoor
