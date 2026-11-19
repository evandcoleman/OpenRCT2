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
#include "../object/AnimalObject.h"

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
        // Habitat (D-1003) against what the housed animals want (D-1002). With several species the
        // most demanding one sets each requirement; with no animals both are 0.
        uint32_t waterSources{}; // troughs plus water tiles
        uint32_t enrichmentItems{};
        // M11 (D-2105, D-2115): the pen's troughs, dry ones included, and the emptiest one's water as a percentage of
        // a full trough (none without troughs).
        uint32_t troughs{};
        std::optional<uint8_t> lowestTroughPercent;
        uint8_t spacePerAnimalWanted{}; // tiles
        uint8_t enrichmentWanted{};     // items
        // M9 (D-1905): animals the pen holds before it is crowded, for the most demanding species in it
        // (every tile when empty); how many of its animals are juveniles; whether they may breed (D-1910).
        uint32_t capacity{};
        uint32_t juveniles{};
        bool breedingAllowed{ true };
        // M23 (D-3318): whether the pen has an encounter hatch, the sessions its animals have served today and the
        // number they take comfortably (each encounter species' daily allowance per animal, summed).
        bool hasKiosk{};
        uint32_t encountersToday{};
        uint32_t encountersComfortable{};
        // Where a camera looks at the whole enclosure: its centroid when that lies inside it,
        // otherwise the nearest enclosure tile's centre; z is the ground there.
        CoordsXYZ viewCentre;
    };

    // `species` resolves housed animals' species; empty means the context's loaded objects.
    std::optional<EnclosureSummary> SummariseEnclosure(
        GameState_t& gameState, EnclosureId id, const SpeciesLookup& species = {});
} // namespace OpenRCT2::Zoo
