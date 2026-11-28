/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "LayoutJson.h"
#include "LayoutParse.h"

#include <string>
#include <vector>

namespace OpenRCT2::Zoo::Layout::Detail
{
    // The parts of ParseLayout that live in their own files. Both run on a layout every field of which read cleanly.

    // Folds the base height, the heightmap and the regions into one grid (D-3701), matches each border cell to its
    // interior neighbour so no ring of slopes forms at the map edge, and settles the slopes into
    // `layout.settledTerrain`. Reports a heightmap that cannot be read or does not fit.
    void ResolveLayoutTerrain(ParkLayout& layout, const HeightmapReader& readHeightmap, const std::string& layoutDir, ErrorSink& errors);

    // The checks that need the whole layout and its terrain (D-3706, D-3707): pens (overlap, limits, shape, gate, pool,
    // habitat), paths, the entrance and shops on usable ground, water that would flood something, money.
    void ValidateLayoutGeometry(const ParkLayout& layout, ErrorSink& errors);

    // The tiles a pen covers, row-major without duplicates.
    std::vector<TileCoordsXY> PenTiles(const std::vector<TileRect>& rects);

    // Where a pen's loose habitat (foliage) may not go: its pool, and any tile whose ground is not flat (small scenery
    // needs flat ground, D-3713).
    std::vector<TileCoordsXY> HabitatAvoidTiles(const ParkLayout& layout, const LayoutPen& pen);
} // namespace OpenRCT2::Zoo::Layout::Detail
