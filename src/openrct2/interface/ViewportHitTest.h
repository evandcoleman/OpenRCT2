/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "Viewport.h"

namespace OpenRCT2
{
    // Zoo fork: the viewport hit test below the window lookup. `rt` is a 1x1 render target at the cursor (as
    // GetMapCoordinatesFromPosWindow builds it), so a test can ask what a click at a given point resolves to without a
    // window. Includes the zoo's animal preference (D-3580).
    InteractionInfo GetMapCoordinatesFromRenderTarget(
        Drawing::RenderTarget& rt, ViewportFlags viewFlags, uint8_t rotation, ViewportInteractionItems flags);
} // namespace OpenRCT2
