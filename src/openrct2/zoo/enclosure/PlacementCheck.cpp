/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "PlacementCheck.h"

#include "../../localisation/StringIds.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        // The detector stops at the first problem its fill meets, so an open field next to a
        // path reports pathInside. The message is chosen from the clicked tile instead.
        StringId NotEnclosedMessage(const IEnclosureMapView& map, const TileCoordsXY& tile, RegionReason reason)
        {
            const auto contents = map.contents(tile);
            if (contents.lowestPathZ.has_value() || contents.hasTrack || contents.hasEntrance)
                return STR_ZOO_ENCLOSURE_HAS_PATH;
            if (reason == RegionReason::tooLarge)
                return STR_ZOO_ENCLOSURE_TOO_LARGE;
            return STR_ZOO_AREA_NOT_ENCLOSED;
        }
    } // namespace

    PlacementCheck CheckAnimalPlacement(const IEnclosureMapView& map, const TileCoordsXY& tile, const DetectorOptions& options)
    {
        auto region = DetectRegion(map, tile, options);
        if (!region.enclosed)
            return { false, NotEnclosedMessage(map, tile, region.reason), {} };
        return { true, kStringIdNone, std::move(region.tiles) };
    }
} // namespace OpenRCT2::Zoo
