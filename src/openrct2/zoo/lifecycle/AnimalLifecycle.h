/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../object/AnimalObject.h"

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    /**
     * The game side of the lifecycle rules (D-1901): reads and writes Animal entities, in entity list order.
     *
     * After a load (D-1903). In a park saved before M9 (`legacyPark`), every animal of a species with a lifecycle
     * becomes a young adult with its placement lifespan, and sexes alternate in list order within each
     * (pen, species), female first, so no randomness is drawn. Otherwise loaded values are kept but put back in
     * range for the species: a pregnancy is clamped to the gestation, a litter to the species' largest, a
     * cooldown to its interval, and only females are pregnant. Animals of a species without a lifecycle have it
     * cleared.
     */
    void SanitiseLifecycleOnLoad(GameState_t& gameState, const SpeciesLookup& speciesLookup, bool legacyPark);
} // namespace OpenRCT2::Zoo
