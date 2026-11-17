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
#include "EnclosureDetector.h"

#include <vector>

namespace OpenRCT2::Zoo
{
    // Whether an animal can be put on a tile, as far as its enclosure is concerned.
    struct PlacementCheck
    {
        bool enclosed{};
        StringId error{ kStringIdNone };  // why not, when !enclosed
        std::vector<TileCoordsXY> tiles; // the enclosed region, row-major; empty unless enclosed
    };

    /**
     * Detects the region around `tile` and picks the message a player sees when it is not
     * an enclosure. Used by AnimalPlaceAction and by the placement tool's highlight.
     */
    PlacementCheck CheckAnimalPlacement(
        const IEnclosureMapView& map, const TileCoordsXY& tile, const DetectorOptions& options = {});
} // namespace OpenRCT2::Zoo
