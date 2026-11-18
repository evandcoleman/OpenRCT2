/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "RideViewBonus.h"

#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/TrackElement.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../guest/EnclosureAttractionProvider.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        bool HasTrackOf(RideId ride, const TileCoordsXY& tile)
        {
            if (!MapIsLocationValid(tile.toCoordsXY()))
                return false;
            auto view = TileElementsView<TrackElement>(tile);
            return std::any_of(view.begin(), view.end(), [ride](const TrackElement* track) {
                return !track->isGhost() && track->getRideIndex() == ride;
            });
        }

        // Whether the ride has track on this tile or one of its eight neighbours.
        bool SeesTile(RideId ride, const TileCoordsXY& tile)
        {
            for (int32_t dy = -1; dy <= 1; dy++)
                for (int32_t dx = -1; dx <= 1; dx++)
                    if (HasTrackOf(ride, { tile.x + dx, tile.y + dy }))
                        return true;
            return false;
        }
    } // namespace

    std::vector<PenView> PensSeenByRide(RideId ride, const EnclosureRegistry& pens, const SpeciesLookup& speciesLookup)
    {
        std::vector<PenView> views;
        for (const auto& pen : pens.all())
        {
            const auto seen = static_cast<uint32_t>(std::count_if(
                pen.tiles.begin(), pen.tiles.end(), [ride](const TileCoordsXY& tile) { return SeesTile(ride, tile); }));
            if (seen > 0)
                views.push_back({ pen.id, seen, AttractionValue(AudienceOf(pen.id, speciesLookup)) });
        }
        return views;
    }

    int32_t RideViewExcitementBonus(std::span<const PenView> views)
    {
        uint64_t total = 0;
        for (const auto& view : views)
            total += uint64_t{ view.tilesSeen } * view.attraction / kRideViewBonusDivisor;
        return static_cast<int32_t>(std::min<uint64_t>(total, kRideViewBonusCap));
    }
} // namespace OpenRCT2::Zoo
