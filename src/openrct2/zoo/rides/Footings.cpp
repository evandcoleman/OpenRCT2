/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Footings.h"

#include "../../ride/TrackData.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../../ride/ted/TrackElementDescriptor.h"
#include "../../world/tile_element/TrackElement.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        // A one-tile piece that neither turns, climbs nor banks: the only kind a run thins out.
        bool IsStraightLevelPiece(const TrackElement& track)
        {
            const auto& ted = TrackMetadata::GetTrackElementDescriptor(track.getTrackType());
            const auto& coordinates = ted.coordinates;
            const auto& definition = ted.definition;
            return coordinates.rotationBegin == coordinates.rotationEnd && coordinates.x == 0 && coordinates.y == 0
                && coordinates.zBegin == coordinates.zEnd && definition.pitchStart == TrackMetadata::TrackPitch::none
                && definition.pitchEnd == TrackMetadata::TrackPitch::none && definition.rollStart == TrackMetadata::TrackRoll::none
                && definition.rollEnd == TrackMetadata::TrackRoll::none;
        }
    } // namespace

    bool IsFootingTile(const TrackElement& track, const TileCoordsXY& tile)
    {
        if (!IsStraightLevelPiece(track))
            return true;
        const int32_t phase = (tile.x - tile.y) % kPylonSpacing;
        return phase == 0;
    }

    bool TrackSupportStands(const TrackElement& track, const TileCoordsXY& tile, const EnclosureRegistry* pens)
    {
        // Only a pen with animals in it is an enclosure (D-102); outside one, every support paints.
        return IsFootingTile(track, tile) || pens == nullptr || !pens->findByTile(tile).has_value();
    }
} // namespace OpenRCT2::Zoo
