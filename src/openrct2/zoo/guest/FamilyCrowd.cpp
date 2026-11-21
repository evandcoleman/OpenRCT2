/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FamilyCrowd.h"

namespace OpenRCT2::Zoo
{
    IntensityRange FamilyIntensity(IntensityRange drawn)
    {
        return drawn.withMinimum(kFamilyMinimumIntensity);
    }
} // namespace OpenRCT2::Zoo
