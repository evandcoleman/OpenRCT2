/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/StringTypes.h"
#include "../Location.hpp"
#include "HeightMap.hpp"

#include <cstdint>

struct Image;

namespace OpenRCT2::World::MapGenerator
{
    struct Settings;

    // The tile a heightmap pixel lands on. The height map leaves out the empty tiles around the map, so pixel (0, 0) is tile
    // (1, 1), and the world's x and y axes are flipped against the image's.
    TileCoordsXY HeightmapCoordToTileCoordsXY(uint32_t x, uint32_t y);

    // M25 (D-3702): decodes a 32-bit image into a one-byte-per-pixel height map (the average of red, green and blue),
    // cropped to at most `maxSide` pixels each way. Pure: no game state, no error dialogs. Throws std::invalid_argument
    // for an image that is not 32-bit.
    HeightMap HeightMapFromImage(const Image& image, uint32_t maxSide = UINT32_MAX);

    bool LoadHeightmapImage(const utf8* path);
    void UnloadHeightmapImage();
    void GenerateFromHeightmapImage(Settings* settings);
} // namespace OpenRCT2::World::MapGenerator
