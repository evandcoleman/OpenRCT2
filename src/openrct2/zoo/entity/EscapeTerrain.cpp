/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EscapeTerrain.h"

#include "../enclosure/EnclosureDetector.h"

#include <cstdlib>

namespace OpenRCT2::Zoo
{
    bool CanEscapeeStep(
        const IEnclosureMapView& map, const TileCoordsXY& from, const TileCoordsXY& to, Direction direction,
        uint8_t barrierStrength, WaterAccess access)
    {
        if (!map.isValid(to) || !map.isInPark(to) || IsEdgeBlocked(map, from, direction, kAnimalClearance, barrierStrength))
            return false;
        const auto contents = map.contents(to);
        // A swimmer moves on the water's surface, so it climbs from surface to surface, not down to the bed (D-3739).
        const auto footZ = [&](const TileCoordsXY& tile, int32_t depth) {
            return map.surfaceZ(tile) + (access == WaterAccess::swim ? depth : 0);
        };
        if (std::abs(footZ(to, contents.waterDepth) - footZ(from, map.contents(from).waterDepth)) > kEscapeMaxClimb)
            return false;
        return !TrackBlocksAnimals(contents) && !contents.hasEntrance && !contents.hasLargeScenery
            && (contents.waterDepth <= kEscapeMaxClimb || access == WaterAccess::swim);
    }
} // namespace OpenRCT2::Zoo
