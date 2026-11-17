/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../sim/SimModule.h"
#include "enclosure/EnclosureRegistry.h"
#include "guest/ViewCooldowns.h"
#include "welfare/Habitat.h"

#include <vector>

namespace OpenRCT2::Zoo
{
    /**
     * All per-game zoo state. Lives in GameState_t::modules, so a new game or a load
     * starts from a fresh instance.
     */
    struct ZooState final : Sim::IModuleState
    {
        EnclosureRegistry enclosures;
        // Guests who viewed an enclosure recently and may not view it again yet (D-805).
        ViewCooldowns viewCooldowns;

        // What each enclosure offers (water, enrichment), sorted by id. Derived from the map after
        // every recompute, so it is not saved (D-1003).
        std::vector<EnclosureHabitat> habitats;
        // Guests frightened by an escaped animal, over the whole game (saved, D-1006).
        uint32_t guestsScared{};

        // Null when the enclosure is unknown or has not been scanned yet.
        [[nodiscard]] const EnclosureHabitat* findHabitat(EnclosureId id) const;

        // Set when an executed action may have changed fences or land; the next zoo tick
        // recomputes enclosures and clears it.
        bool enclosuresDirty{};
    };

    ZooState& GetZooState(GameState_t& gameState);

    // How many animals live in one enclosure.
    struct EnclosureHeadcount
    {
        EnclosureId enclosure;
        uint16_t animals{};
    };

    // Housed animals per enclosure, sorted by enclosure id (unhoused animals are left out).
    std::vector<EnclosureHeadcount> CountAnimalsByEnclosure();
} // namespace OpenRCT2::Zoo
