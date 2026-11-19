/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *
 *****************************************************************************/

#include "ServiceOnFootings.h"

#include "../../GameState.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/TrackElement.h"
#include "../../world/tile_element/SmallSceneryElement.h"
#include "../welfare/Habitat.h"
#include "PenBuildCheck.h"
#include "TrackClearance.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    bool HasTroughAt(const TileCoordsXY& tile)
    {
        for (const auto* scenery : TileElementsView<SmallSceneryElement>(tile))
            if (!scenery->isGhost() && LoadedSceneryHasTag(scenery->getEntryIndex(), kWaterTag))
                return true;
        return false;
    }

    std::vector<HangingRideInPen> FindHangingRidesInPens(
        const GameState_t& gameState, const IEnclosureMapView& view, const PenEvidence& evidence)
    {
        std::vector<HangingRideInPen> found;
        for (int32_t y = 0; y < gameState.mapSize.y; y++)
        {
            for (int32_t x = 0; x < gameState.mapSize.x; x++)
            {
                const TileCoordsXY tile{ x, y };
                for (const auto* track : TileElementsView<TrackElement>(tile))
                {
                    const auto drop = HangingDropZ(track->getRideType());
                    const auto clearance = view.trackClearanceZ(tile);
                    const bool carHangsIn = drop > 0 && track->getBaseZ() >= clearance && track->getBaseZ() - drop < clearance;
                    const auto ride = track->getRideIndex();
                    const bool seen = std::any_of(found.begin(), found.end(), [ride](const auto& f) { return f.ride == ride; });
                    if (carHangsIn && !seen && IsInPen(view, evidence, tile))
                        found.push_back({ ride, tile });
                }
            }
        }
        return found;
    }

    std::vector<TileCoordsXY> FindServiceObjectsOnFootings(const GameState_t& gameState, const IEnclosureMapView& view, const PenEvidence& evidence)
    {
        std::vector<TileCoordsXY> found;
        for (int32_t y = 0; y < gameState.mapSize.y; y++)
        {
            for (int32_t x = 0; x < gameState.mapSize.x; x++)
            {
                const TileCoordsXY tile{ x, y };
                if (HasTroughAt(tile) && IsFootingInPen(view, evidence, tile))
                    found.push_back(tile);
            }
        }
        return found;
    }
} // namespace OpenRCT2::Zoo
