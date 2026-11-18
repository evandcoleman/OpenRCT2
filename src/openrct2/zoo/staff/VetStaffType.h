/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

namespace OpenRCT2
{
    struct StaffTypeDescriptor;
}

namespace OpenRCT2::Zoo
{
    // The vet's row in the core staff-type table (M11, D-2110); ZooModule registers it.
    const StaffTypeDescriptor& GetVetStaffTypeDescriptor();
} // namespace OpenRCT2::Zoo
