/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../localisation/StringIdType.h"

#include <optional>

namespace OpenRCT2
{
    struct Staff;
}

namespace OpenRCT2::Zoo
{
    /**
     * What a zookeeper or vet is doing, for the staff list and the staff window (M13, D-2305): "Feeding animals",
     * "Cleaning enclosure", "Refilling trough", "Recapturing animal", "Treating animal". Read from the committed
     * state (PeepState and the visit's task), so it needs no field of its own. nullopt when the staff member is just
     * on the path, which the core words as "Walking".
     */
    [[nodiscard]] std::optional<StringId> StaffTaskText(const Staff& staff);
} // namespace OpenRCT2::Zoo
