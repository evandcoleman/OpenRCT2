/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EnclosureMapView.h"

#include "../../object/WallSceneryEntry.h"
#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/SurfaceElement.h"
#include "../../world/tile_element/TileElement.h"
#include "../../world/tile_element/WallElement.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    bool IsNonDoorWall(const WallElement& wall)
    {
        const auto* entry = wall.getEntry();
        return entry == nullptr || !entry->flags.has(WallSceneryFlag::isDoor);
    }

    EnclosureMapView::EnclosureMapView(BarrierPredicate isBarrier)
        : _isBarrier(std::move(isBarrier))
    {
    }

    bool EnclosureMapView::isValid(const TileCoordsXY& tile) const
    {
        const auto coords = tile.toCoordsXY();
        return MapIsLocationValid(coords) && !MapIsEdge(coords);
    }

    bool EnclosureMapView::isInPark(const TileCoordsXY& tile) const
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        return surface != nullptr && surface->getOwnership().has(OwnershipFlag::landOwned);
    }

    int32_t EnclosureMapView::surfaceZ(const TileCoordsXY& tile) const
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        return surface == nullptr ? 0 : surface->getBaseZ();
    }

    TileContents EnclosureMapView::contents(const TileCoordsXY& tile) const
    {
        TileContents result;
        for (const auto* element : TileElementsView(tile))
        {
            if (element->isGhost())
                continue;
            switch (element->getType())
            {
                case TileElementType::path:
                {
                    const auto z = element->getBaseZ();
                    result.lowestPathZ = result.lowestPathZ.has_value() ? std::min(*result.lowestPathZ, z) : z;
                    break;
                }
                case TileElementType::track:
                    result.hasTrack = true;
                    break;
                case TileElementType::entrance:
                    result.hasEntrance = true;
                    break;
                default:
                    break;
            }
        }
        return result;
    }

    std::vector<BarrierWall> EnclosureMapView::barriers(const TileCoordsXY& tile) const
    {
        std::vector<BarrierWall> result;
        for (const auto* wall : TileElementsView<WallElement>(tile))
        {
            if (wall->isGhost() || !_isBarrier(*wall))
                continue;
            result.push_back({ wall->getDirection(), wall->getBaseZ(), wall->getClearanceZ() });
        }
        return result;
    }
} // namespace OpenRCT2::Zoo
