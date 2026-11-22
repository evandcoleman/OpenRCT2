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

#include <array>
#include <cstdint>
#include <optional>

struct PaintSession;

namespace OpenRCT2::Zoo
{
    struct Animal;
    struct AnimalSpecies;

    // An animal's sort box, relative to its position (z absolute).
    struct AnimalBox
    {
        CoordsXYZ offset;
        CoordsXYZ length;
    };

    // Most of its footprint tiles; beside a track support (on a footing tile, D-2827) only its body, so the box never
    // takes in the support's anchor, which the lane keeps the animal clear of. A box that did would leave the sort free
    // to draw the pylon, or a fence behind it, over an animal in front. It is as high as the species stands, and at least
    // 16: the box reaches the sprite's top, so a tall animal's head is not drawn under what is behind it (D-3623).
    [[nodiscard]] AnimalBox AnimalBoundBox(const AnimalSpecies& species, int32_t z, bool besideSupport);

    // The box kept out of the fence plane on each edge of the animal's tile that holds a barrier (`walled`, by
    // direction): a box reaching across a wall's own box leaves the sort free to draw the wall over an animal in front
    // of it (M23b, D-3353: the zebra at a kiosk hatch stands 8 units in from the edge, inside its 12-unit half box).
    [[nodiscard]] AnimalBox ClearOfWalls(const AnimalBox& box, const CoordsXY& position, const std::array<bool, 4>& walled);
    // Whether an animal on `tile` stands beside a footing: a pen tile the map view gives a footing (D-2804, D-2827).
    [[nodiscard]] bool StandsBesideFooting(const TileCoordsXY& tile);

    // Where the ground shadow of a flier is drawn (M21c): under it at the ground z of its tile, only while it is in the
    // air (state flying, above `groundZ`). A perched or landed bird, a walker, and a flier that has not left the ground
    // cast none: a bird on a perch is in contact with its own sprite.
    [[nodiscard]] std::optional<CoordsXYZ> FlierShadowPosition(const Animal& animal, int32_t groundZ);
    // The same with the ground z the sim uses (WalkingZ at the animal's x, y).
    [[nodiscard]] std::optional<CoordsXYZ> FlierShadowPosition(const Animal& animal);

    // Draws an animal at its entity position (feet = anchor), like PaintDuck.
    void PaintAnimal(PaintSession& session, const Animal& animal, int32_t imageDirection);
} // namespace OpenRCT2::Zoo
