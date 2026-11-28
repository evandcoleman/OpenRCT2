/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "PenBuildCheck.h"

#include "../../localisation/StringIds.h"
#include "EnclosureDetector.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // The view as it would be without the park's rides: no track, support or entrance anywhere. The detector then
        // decides on the barriers, the land and the footpaths alone.
        class WithoutRideParts final : public IEnclosureMapView
        {
        public:
            explicit WithoutRideParts(const IEnclosureMapView& inner)
                : _inner(inner)
            {
            }

            bool isValid(const TileCoordsXY& tile) const override
            {
                return _inner.isValid(tile);
            }
            bool isInPark(const TileCoordsXY& tile) const override
            {
                return _inner.isInPark(tile);
            }
            int32_t surfaceZ(const TileCoordsXY& tile) const override
            {
                return _inner.surfaceZ(tile);
            }
            int32_t edgeLowZ(const TileCoordsXY& tile, Direction direction) const override
            {
                return _inner.edgeLowZ(tile, direction);
            }
            int32_t edgeTopZ(const TileCoordsXY& tile, Direction direction) const override
            {
                return _inner.edgeTopZ(tile, direction);
            }
            int32_t trackClearanceZ(const TileCoordsXY& tile) const override
            {
                return _inner.trackClearanceZ(tile);
            }
            std::vector<BarrierWall> barriers(const TileCoordsXY& tile) const override
            {
                return _inner.barriers(tile);
            }
            TileContents contents(const TileCoordsXY& tile) const override
            {
                auto result = _inner.contents(tile);
                result.hasTrack = false;
                result.hasFooting = false;
                result.onFooting = false;
                result.hasEntrance = false;
                return result;
            }

        private:
            const IEnclosureMapView& _inner;
        };
    } // namespace

    bool IsInPen(const IEnclosureMapView& view, const PenEvidence& evidence, const TileCoordsXY& tile)
    {
        if (evidence.registered && evidence.registered(tile))
            return true;
        // No animal stands outside a registered pen, so no ring can be one: skip the flood.
        if (evidence.looseAnimals.empty())
            return false;
        const WithoutRideParts ride{ view };
        if (ProvablyOpen(ride, tile))
            return false;
        const auto region = DetectRegion(ride, tile);
        if (!region.enclosed)
            return false;
        return std::any_of(evidence.looseAnimals.begin(), evidence.looseAnimals.end(), [&region](const TileCoordsXY& animal) {
            return std::binary_search(region.tiles.begin(), region.tiles.end(), animal, TileOrder{});
        });
    }

    StringId RefuseBuildInPen(
        const IEnclosureMapView& view, const PenEvidence& evidence, BuildKind kind, const TileCoordsXY& tile, int32_t underside)
    {
        // A track piece that clears the pen is not inside it, so the cheap comparison goes first.
        if (kind == BuildKind::track && underside >= view.trackClearanceZ(tile))
            return kStringIdNone;
        if (!IsInPen(view, evidence, tile))
            return kStringIdNone;
        switch (kind)
        {
            case BuildKind::track:
                return STR_ZOO_TRACK_TOO_LOW_IN_PEN;
            case BuildKind::maze:
                return STR_ZOO_MAZE_IN_PEN;
            case BuildKind::entrance:
                return STR_ZOO_ENTRANCE_IN_PEN;
        }
        return kStringIdNone;
    }

    bool IsFootingInPen(const IEnclosureMapView& view, const PenEvidence& evidence, const TileCoordsXY& tile)
    {
        return view.isValid(tile) && view.contents(tile).onFooting && IsInPen(view, evidence, tile);
    }
} // namespace OpenRCT2::Zoo
