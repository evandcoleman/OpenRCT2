/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../world/Location.hpp"

#include <cstdint>
#include <optional>

struct PaintSession;

namespace OpenRCT2
{
    struct WallElement;

    // Zoo fork (M13, D-2302): a module may choose the animation frame a door wall is painted with, from the tile's
    // origin and the wall's own direction (its edge of the tile), instead of the element's own (saved) frame. nullopt keeps the element's. It
    // must only read state: painting runs on worker threads.
    using WallDoorFrameProvider = std::optional<uint8_t> (*)(const CoordsXY& tile, uint8_t direction);
    void SetWallDoorFrameProvider(WallDoorFrameProvider provider);
    // The animation frame (with the backwards bit, 1 << 4) a door wall on `tile` (its origin) is painted with: the
    // provider's answer, else the frame saved on the element. The provider is asked about the wall's own edge (the
    // element's direction), never the camera-rotated direction painting uses to pick the image (M14, D-2417).
    [[nodiscard]] uint8_t WallDoorAnimationFrame(const CoordsXY& tile, const WallElement& wall);
} // namespace OpenRCT2

void PaintWall(PaintSession& session, uint8_t direction, int32_t height, const OpenRCT2::WallElement& tileElement);
