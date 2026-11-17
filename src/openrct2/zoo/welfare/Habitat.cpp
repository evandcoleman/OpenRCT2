/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Habitat.h"

#include "../../Context.h"
#include "../../object/Object.h"
#include "../../object/ObjectManager.h"
#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/SmallSceneryElement.h"
#include "../../world/tile_element/SurfaceElement.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureRegistry.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // An animal drinking from a trough stands a quarter tile from it, on a neighbouring tile.
        constexpr int32_t kDrinkSpotInset = 4;

        bool InEnclosure(const Enclosure& enclosure, const TileCoordsXY& tile)
        {
            return std::binary_search(enclosure.tiles.begin(), enclosure.tiles.end(), tile, TileOrder{});
        }

        bool IsFlooded(const TileCoordsXY& tile)
        {
            const auto* surface = MapGetSurfaceElementAt(tile);
            return surface != nullptr && surface->getWaterHeight() > surface->getBaseZ();
        }

        // First neighbour (direction order) inside the enclosure and reachable across an open edge.
        DrinkPoint TroughDrinkPoint(const Enclosure& enclosure, const IEnclosureMapView& map, const TileCoordsXY& trough)
        {
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            {
                const auto neighbour = trough + TileDirectionDelta[d];
                if (!InEnclosure(enclosure, neighbour) || IsEdgeBlocked(map, trough, d))
                    continue;
                const auto towardTrough = DirectionReverse(d);
                const auto spot = neighbour.toCoordsXY().toTileCentre() + CoordsDirectionDelta[towardTrough] / kDrinkSpotInset;
                return { trough, spot, towardTrough };
            }
            // Walled in on all sides: drink standing at the trough.
            return { trough, trough.toCoordsXY().toTileCentre(), 0 };
        }
    } // namespace

    bool LoadedSceneryHasTag(ObjectEntryIndex entryIndex, std::string_view tag)
    {
        const auto* object = GetContext()->GetObjectManager().GetLoadedObject(ObjectType::smallScenery, entryIndex);
        return object != nullptr && object->HasTag(tag);
    }

    EnclosureHabitat ScanHabitat(const Enclosure& enclosure, const IEnclosureMapView& map, const SceneryTagLookup& hasTag)
    {
        EnclosureHabitat habitat;
        habitat.id = enclosure.id;
        for (const auto& tile : enclosure.tiles)
        {
            if (IsFlooded(tile))
            {
                habitat.waterTiles++;
                habitat.drinkPoints.push_back({ tile, tile.toCoordsXY().toTileCentre(), 0 });
            }
            for (const auto* scenery : TileElementsView<SmallSceneryElement>(tile))
            {
                if (scenery->isGhost())
                    continue;
                const auto entry = scenery->getEntryIndex();
                if (hasTag(entry, kWaterTag))
                {
                    habitat.troughs++;
                    habitat.drinkPoints.push_back(TroughDrinkPoint(enclosure, map, tile));
                }
                if (hasTag(entry, kEnrichmentTag))
                    habitat.enrichmentItems++;
            }
        }
        return habitat;
    }
} // namespace OpenRCT2::Zoo
