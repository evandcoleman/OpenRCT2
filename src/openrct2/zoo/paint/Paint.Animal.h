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
    // to draw the pylon, or a fence behind it, over an animal in front.
    [[nodiscard]] AnimalBox AnimalBoundBox(const AnimalSpecies& species, int32_t z, bool besideSupport);

    // Whether an animal on `tile` stands beside a footing: a pen tile the map view gives a footing (D-2804, D-2827).
    [[nodiscard]] bool StandsBesideFooting(const TileCoordsXY& tile);

    // Draws an animal at its entity position (feet = anchor), like PaintDuck.
    void PaintAnimal(PaintSession& session, const Animal& animal, int32_t imageDirection);
} // namespace OpenRCT2::Zoo
