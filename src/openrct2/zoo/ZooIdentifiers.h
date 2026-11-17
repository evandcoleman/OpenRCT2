/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/Identifier.hpp"

#include <cstdint>
#include <limits>

namespace OpenRCT2::Zoo
{
    using EnclosureId = TIdentifier<uint16_t, std::numeric_limits<uint16_t>::max(), struct EnclosureIdTag>;
} // namespace OpenRCT2::Zoo
