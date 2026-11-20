/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Zoo fork (M24c, D-3420): the aquarium house, drawn one tile column at a time. The object holds, for each view, the
// house cut into its nine tile columns, every slice anchored (like the whole render it was cut from) on the centre
// tile's origin. So each of the nine track tiles draws its own column, offset back to the centre tile, inside its own
// bound box: a guest on a path beside the house sorts against the column of the tile it stands next to, never against
// one image spanning all nine tiles (test/tests/zoo/ZooAquariumAnchorTests.cpp).
// Image layout (tools/zoo-art/zoo_common.py building_slots): 3 preview slots, then view v's slice of the tile at screen
// position p at Cars[0].baseImageId + 9v + p, where p = kTrackMap3x3[direction][sequence] (1 top, 3 right, 6 left,
// 7 bottom) and v is the view's direction.

#include "../../../GameState.h"
#include "../../../entity/EntityRegistry.h"
#include "../../../interface/Viewport.h"
#include "../../../ride/Ride.h"
#include "../../../ride/RideEntry.h"
#include "../../../ride/ted/TrackElemType.h"
#include "../../../ride/TrackPaint.h"
#include "../../../ride/Vehicle.h"
#include "../../../world/tile_element/TrackElement.h"
#include "../../Paint.h"
#include "../../support/WoodenSupports.h"
#include "../../tile_element/Segment.h"

using namespace OpenRCT2;

namespace
{
    constexpr int32_t kTiles = 9;
    constexpr int32_t kHouseHeight = 81; // tools/zoo-art/models/aquarium_parts.py HEIGHT
    constexpr int32_t kClearance = 96;   // kAquariumRTD's clearance height

    // The offset from the tile at screen position p back to the centre tile, in the unrotated frame the engine rotates
    // by the view (the flatTrack3x3 sequence offsets, negated; the Crooked House uses the same frame).
    constexpr CoordsXY kToCentre[kTiles] = {
        { 0, 0 }, { 32, 32 }, { 32, 0 }, { 32, -32 }, { 0, 32 }, { 0, -32 }, { -32, 32 }, { -32, -32 }, { -32, 0 },
    };

    void PaintAquarium(
        PaintSession& session, const Ride& ride, uint8_t trackSequence, uint8_t direction, int32_t height,
        const TrackElement& trackElement, SupportType supportType)
    {
        const uint8_t tile = kTrackMap3x3[direction][trackSequence];
        const auto colour = GetStationColourScheme(session, trackElement);
        WoodenASupportsPaintSetupRotated(
            session, WoodenSupportType::truss, WoodenSupportSubType::neSw, direction, height, colour);
        const auto* rideEntry = ride.getRideEntry();
        if (rideEntry != nullptr)
        {
            if (ride.flags.has(RideFlag::onTrack))
            {
                // clicking the house opens the ride, as the Crooked House's does
                auto* vehicle = getGameState().entities.getEntity<Vehicle>(ride.vehicles[0]);
                if (vehicle != nullptr)
                {
                    session.InteractionType = ViewportInteractionItem::entity;
                    session.CurrentlyDrawnEntity = vehicle;
                }
            }
            const auto image = rideEntry->Cars[0].baseImageId + direction * kTiles + tile;
            const auto& toCentre = kToCentre[tile];
            PaintAddImageAsParent(
                session, colour.WithIndex(image), { toCentre, height },
                { { 0, 0, height }, { 32, 32, kHouseHeight } });
            session.CurrentlyDrawnEntity = nullptr;
            session.InteractionType = ViewportInteractionItem::ride;
        }
        PaintUtilSetSegmentSupportHeight(session, kSegmentsAll, 0xFFFF, 0);
        PaintUtilSetGeneralSupportHeight(session, height + kClearance);
    }
} // namespace

TrackPaintFunction GetTrackPaintFunctionAquarium(TrackElemType trackType)
{
    if (trackType != TrackElemType::flatTrack3x3)
        return TrackPaintFunctionDummy;
    return PaintAquarium;
}
