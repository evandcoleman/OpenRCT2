/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Footings.h"

#include "../../paint/support/MetalSupports.h"
#include "../../paint/support/WoodenSupports.h"
#include "../../ride/TrackData.h"
#include "../../ride/TrackPaint.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../../ride/ted/TrackElementDescriptor.h"
#include "../../world/tile_element/TrackElement.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        // A one-tile piece that neither turns, climbs nor banks: the only kind a run thins out.
        bool IsStraightLevelPiece(TrackElemType type)
        {
            const auto& ted = TrackMetadata::GetTrackElementDescriptor(type);
            const auto& coordinates = ted.coordinates;
            const auto& definition = ted.definition;
            return coordinates.rotationBegin == coordinates.rotationEnd && coordinates.x == 0 && coordinates.y == 0
                && coordinates.zBegin == coordinates.zEnd && definition.pitchStart == TrackMetadata::TrackPitch::none
                && definition.pitchEnd == TrackMetadata::TrackPitch::none && definition.rollStart == TrackMetadata::TrackRoll::none
                && definition.rollEnd == TrackMetadata::TrackRoll::none;
        }
    } // namespace

    // Where the piece's support paints (M18 review P1-C): its track sequence carries one, and a support that
    // alternates paints only where upstream's parity rule puts it. A straight level run is thinned further to every
    // kPylonSpacing-th tile of that phase. Pathing and the support paint gate both use this, so a footing is a pylon.
    bool IsFootingTile(const TrackElement& track, const TileCoordsXY& tile)
    {
        return IsFootingTile(track.getTrackType(), track.getSequenceIndex(), tile);
    }

    bool IsFootingTile(TrackElemType type, uint8_t sequence, const TileCoordsXY& tile)
    {
        if (!SupportPaints(type, sequence, tile))
            return false;
        if (!IsStraightLevelPiece(type))
            return true;
        const int32_t phase = (tile.x - tile.y) % kPylonSpacing;
        return phase == 0;
    }

    bool SupportPaints(TrackElemType type, uint8_t sequence, const TileCoordsXY& tile)
    {
        const auto& ted = TrackMetadata::GetTrackElementDescriptor(type);
        if (sequence >= ted.sequenceData.numSequences)
            return false;
        const auto& descriptor = ted.sequenceData.sequences[sequence];
        const bool hasSupport = descriptor.metalSupports.place != MetalSupportPlace::none
            || descriptor.woodenSupports.subType != WoodenSupportSubType::null;
        if (!hasSupport)
            return false;
        return !descriptor.metalSupports.alternates || TrackPaintUtilShouldPaintSupports(tile.toCoordsXY());
    }

    bool TrackSupportStands(const TrackElement& track, const TileCoordsXY& tile, const EnclosureRegistry* pens)
    {
        // Only a pen with animals in it is an enclosure (D-102); outside one, every support paints. The pen checks go
        // first so a park without pens (every upstream park) never reaches the track metadata.
        return pens == nullptr || pens->all().empty() || !pens->findByTile(tile).has_value() || IsFootingTile(track, tile);
    }

    CoordsXY FootingAnchor(const TrackElement& track)
    {
        const auto& ted = TrackMetadata::GetTrackElementDescriptor(track.getTrackType());
        const auto sequence = track.getSequenceIndex();
        if (sequence < ted.sequenceData.numSequences)
        {
            const auto place = ted.sequenceData.sequences[sequence].metalSupports.place;
            if (place != MetalSupportPlace::none)
                return MetalSupportAnchor(place, track.getDirection());
        }
        return { kCoordsXYHalfTile, kCoordsXYHalfTile };
    }
} // namespace OpenRCT2::Zoo
