/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdint>

namespace OpenRCT2::Zoo
{
    // Hard cap on animals in a park (PLAN open question 11, performance budget).
    constexpr uint16_t kMaxAnimalsInPark = 1000;
    // Entity headroom kept for guests and staff, matching StaffHireNewAction.
    constexpr uint16_t kMinFreeEntitiesForAnimal = 400;

    /**
     * How many animals a park may hold (D-1905). Buying and breeding both respect it. The defaults are the
     * game's; tests inject smaller ones through ZooModule.
     */
    struct PopulationLimits
    {
        uint16_t maxAnimals{ kMaxAnimalsInPark };
        uint16_t minFreeEntities{ kMinFreeEntitiesForAnimal };

        bool operator==(const PopulationLimits&) const = default;
    };
} // namespace OpenRCT2::Zoo
