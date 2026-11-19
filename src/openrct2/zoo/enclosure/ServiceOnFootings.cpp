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
#include "../../world/tile_element/SmallSceneryElement.h"
#include "../welfare/Habitat.h"
#include "PenBuildCheck.h"

namespace OpenRCT2::Zoo
{
    std::vector<TileCoordsXY> FindServiceObjectsOnFootings(const GameState_t& gameState, const IEnclosureMapView& view, const PenEvidence& evidence)
    {
        std::vector<TileCoordsXY> found;
        for (int32_t y = 0; y < gameState.mapSize.y; y++)
        {
            for (int32_t x = 0; x < gameState.mapSize.x; x++)
            {
                const TileCoordsXY tile{ x, y };
                bool hasTrough = false;
                for (const auto* scenery : TileElementsView<SmallSceneryElement>(tile))
                    hasTrough = hasTrough || (!scenery->isGhost() && LoadedSceneryHasTag(scenery->getEntryIndex(), kWaterTag));
                if (hasTrough && IsFootingInPen(view, evidence, tile))
                    found.push_back(tile);
            }
        }
        return found;
    }
} // namespace OpenRCT2::Zoo
