/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "object/AnimalObject.h"

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    // D-1801: a zoo park is one with any species (animal object) loaded. Derived from the objects, never saved,
    // so upstream parks, and editor parks before a species is selected, keep upstream behaviour.
    [[nodiscard]] bool IsZooPark(const SpeciesLookup& lookup);
    // The same, looked up in the context's object manager.
    [[nodiscard]] bool IsZooPark();

    // D-1802: a zoo park hides rides unless its ridesEnabled flag is on (off by default).
    [[nodiscard]] bool RidesHidden(const GameState_t& gameState, const SpeciesLookup& lookup);
} // namespace OpenRCT2::Zoo
