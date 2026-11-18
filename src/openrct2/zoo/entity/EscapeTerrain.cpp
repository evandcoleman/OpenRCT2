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
        uint8_t barrierStrength)
    {
        if (!map.isValid(to) || !map.isInPark(to) || IsEdgeBlocked(map, from, direction, kAnimalClearance, barrierStrength))
            return false;
        if (std::abs(map.surfaceZ(to) - map.surfaceZ(from)) > kEscapeMaxClimb)
            return false;
        const auto contents = map.contents(to);
        return !TrackBlocksAnimals(contents) && !contents.hasEntrance && !contents.hasLargeScenery
            && contents.waterDepth <= kEscapeMaxClimb;
    }
} // namespace OpenRCT2::Zoo
