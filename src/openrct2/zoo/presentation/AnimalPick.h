/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../drawing/ImageId.hpp"
#include "../../interface/Viewport.h"

#include <cstdint>
#include <functional>

namespace OpenRCT2::Drawing
{
    struct RenderTarget;
}

namespace OpenRCT2::Zoo
{
    // Whether the sprite `image` drawn at `pos` (zoom-0 screen coordinates) has an opaque pixel under the cursor.
    using SpritePixelTest = std::function<bool(ImageId image, const ScreenCoordsXY& pos)>;

    // The info click's pick of an animal (D-3580). Upstream resolves a click to the last-drawn sprite whose own pixel lies
    // under the cursor, so a guest drawn in front of an animal hides it, and a click that lands beside a small animal
    // falls through to the nearest guest. `info` is that upstream result for the 1x1 target `rt` at the cursor.
    // - The cursor on an animal's pixels picks the animal over a guest or staff member there.
    // - A small animal (meerkat, tortoise) is also picked within a few pixels of its sprite, so a guest next to it does
    //   not take the click.
    // - Anything else, including a ride, an entrance, a vehicle and every park with no animals, is returned unchanged.
    [[nodiscard]] InteractionInfo PreferAnimal(
        const InteractionInfo& info, const Drawing::RenderTarget& rt, uint8_t rotation, const SpritePixelTest& hasPixel);
} // namespace OpenRCT2::Zoo
