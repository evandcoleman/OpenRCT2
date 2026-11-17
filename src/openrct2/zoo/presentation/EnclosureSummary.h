/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../Identifiers.h"
#include "../../world/Location.hpp"
#include "../ZooIdentifiers.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    // What the enclosure window shows. Read-only: built from the registry and the animal list.
    struct EnclosureSummary
    {
        EnclosureId id;
        size_t tileCount{};
        std::vector<EntityId> animals; // housed animals, in entity id order
        uint16_t foodStock{};
        uint32_t views{};
        std::optional<int32_t> meanViewSatisfaction; // none until the first view
        std::optional<uint8_t> meanWelfare;          // none without animals
        // Where a camera looks at the whole enclosure: its centroid when that lies inside it,
        // otherwise the nearest enclosure tile's centre; z is the ground there.
        CoordsXYZ viewCentre;
    };

    std::optional<EnclosureSummary> SummariseEnclosure(GameState_t& gameState, EnclosureId id);
} // namespace OpenRCT2::Zoo
