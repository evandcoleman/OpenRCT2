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
#include "../../interface/Cursors.h"
#include "../../object/Object.h"
#include "../../object/ObjectManager.h"
#include "../../object/SmallSceneryObject.h"
#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/SmallSceneryElement.h"
#include "../../world/tile_element/SurfaceElement.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/AnimalRoute.h"

#include <algorithm>
#include <limits>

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

        void CountSurface(std::vector<SurfaceTileCount>& counts, ObjectEntryIndex surface)
        {
            auto it = std::lower_bound(counts.begin(), counts.end(), surface, [](const SurfaceTileCount& c, ObjectEntryIndex key) {
                return c.surface < key;
            });
            if (it == counts.end() || it->surface != surface)
                it = counts.insert(it, { surface, 0 });
            it->tiles++;
        }

        bool IsFlooded(const TileCoordsXY& tile)
        {
            const auto* surface = MapGetSurfaceElementAt(tile);
            return surface != nullptr && surface->getWaterHeight() > surface->getBaseZ();
        }
    } // namespace

    CoordsXY EdgeStandingSpot(const TileCoordsXY& penTile, Direction towardEdge)
    {
        return penTile.toCoordsXY().toTileCentre() + CoordsDirectionDelta[towardEdge] / kDrinkSpotInset;
    }

    static void AddShorePoints(
        std::vector<ShorePoint>& points, const Enclosure& enclosure, const IEnclosureMapView& map, const TileCoordsXY& water)
    {
        for (Direction d = 0; d < kNumOrthogonalDirections; d++)
        {
            const auto neighbour = water + TileDirectionDelta[d];
            if (!InEnclosure(enclosure, neighbour) || IsEdgeBlocked(map, water, d) || map.contents(neighbour).waterDepth > 0
                || map.contents(neighbour).hasTrough)
                continue;
            const auto towardWater = DirectionReverse(d);
            points.push_back({ water, EdgeStandingSpot(neighbour, towardWater), towardWater });
        }
    }

    DrinkPoint TroughDrinkPoint(
        const Enclosure& enclosure, const IEnclosureMapView& map, const TileCoordsXY& trough, int32_t baseZ)
    {
        // The stand: a neighbour on dry land with no trough of its own (D-3595), the first in direction order that opens
        // onto the most of the pen, so a trough in a corridor is served from the side the animals are on; failing that,
        // any open neighbour.
        std::optional<Direction> best;
        size_t bestReach = 0;
        std::optional<Direction> firstOpen;
        for (Direction d = 0; d < kNumOrthogonalDirections; d++)
        {
            const auto neighbour = trough + TileDirectionDelta[d];
            if (!InEnclosure(enclosure, neighbour) || IsEdgeBlocked(map, trough, d))
                continue;
            if (!firstOpen.has_value())
                firstOpen = d;
            const auto contents = map.contents(neighbour);
            if (contents.waterDepth > 0 || contents.hasTrough)
                continue;
            const auto reach = ReachableTiles(enclosure, map, { neighbour }, WaterAccess::dry).size();
            if (reach > bestReach)
            {
                best = d;
                bestReach = reach;
            }
        }
        if (const auto d = best.has_value() ? best : firstOpen; d.has_value())
        {
            const auto neighbour = trough + TileDirectionDelta[*d];
            const auto towardTrough = DirectionReverse(*d);
            return { trough, EdgeStandingSpot(neighbour, towardTrough), towardTrough, true, baseZ };
        }
        // Walled in on all sides: drink standing at the trough.
        return { trough, trough.toCoordsXY().toTileCentre(), 0, true, baseZ };
    }

    bool LoadedSceneryHasTag(ObjectEntryIndex entryIndex, std::string_view tag)
    {
        const auto* object = GetContext()->GetObjectManager().GetLoadedObject(ObjectType::smallScenery, entryIndex);
        return object != nullptr && object->HasTag(tag);
    }

    SceneryCover CoverFromTags(bool tagFoliage, bool tagShade)
    {
        return { tagFoliage, tagFoliage || tagShade };
    }

    SceneryCover ClassifyLegacyCover(const SmallSceneryEntry& entry)
    {
        switch (entry.tool_id)
        {
            case CursorID::treeDown:
                return { true, entry.flags.has(SmallSceneryFlag::isTree) };
            case CursorID::flowerDown:
                return { true, false };
            default:
                return {};
        }
    }

    SceneryCover LoadedSceneryCover(ObjectEntryIndex entryIndex)
    {
        auto* object = GetContext()->GetObjectManager().GetLoadedObject(ObjectType::smallScenery, entryIndex);
        if (object == nullptr)
            return {};
        // The zoo's own scenery says what it is with its tags; RCT2's carries none (D-3491).
        if (!object->GetTags().empty())
            return CoverFromTags(object->HasTag(kFoliageTag), object->HasTag(kShadeTag));
        const auto* legacy = static_cast<const SmallSceneryEntry*>(object->GetLegacyData());
        return legacy != nullptr ? ClassifyLegacyCover(*legacy) : SceneryCover{};
    }

    EnclosureHabitat ScanHabitat(
        const Enclosure& enclosure, const IEnclosureMapView& map, const SceneryTagLookup& hasTag,
        const SceneryCoverLookup& coverOf, std::span<const TroughLevel> troughLevels)
    {
        EnclosureHabitat habitat;
        habitat.id = enclosure.id;
        habitat.kind = enclosure.kind;
        habitat.kiosks = FindKiosks(enclosure, map);
        habitat.tiles = static_cast<uint16_t>(std::min<size_t>(enclosure.tiles.size(), std::numeric_limits<uint16_t>::max()));
        for (const auto& tile : enclosure.tiles)
        {
            if (IsFlooded(tile))
            {
                habitat.waterTiles++;
                if (map.contents(tile).waterDepth >= kDeepWaterDepthZ)
                    habitat.deepWaterTiles++;
                habitat.drinkPoints.push_back({ tile, tile.toCoordsXY().toTileCentre(), 0 });
                AddShorePoints(habitat.shorePoints, enclosure, map, tile);
            }
            if (const auto* surface = MapGetSurfaceElementAt(tile))
                CountSurface(habitat.surfaces, surface->getSurfaceObjectIndex());
            bool hasFoliage = false;
            bool hasShade = false;
            for (const auto* scenery : TileElementsView<SmallSceneryElement>(tile))
            {
                if (scenery->isGhost())
                    continue;
                const auto entry = scenery->getEntryIndex();
                const auto cover = coverOf(entry);
                hasFoliage = hasFoliage || cover.foliage;
                hasShade = hasShade || cover.shade;
                if (hasTag(entry, kWaterTag))
                {
                    const auto baseZ = scenery->getBaseZ();
                    const auto level = TroughLevelAt(troughLevels, tile, baseZ);
                    habitat.troughLevels.push_back({ tile, baseZ, level });
                    if (level == 0)
                    {
                        habitat.emptyTroughs++;
                        continue;
                    }
                    habitat.troughs++;
                    habitat.drinkPoints.push_back(TroughDrinkPoint(enclosure, map, tile, baseZ));
                }
                if (hasTag(entry, kPerchTag))
                    habitat.perches.push_back({ tile, scenery->getClearanceZ() });
                if (hasTag(entry, kEnrichmentTag))
                    habitat.enrichmentItems++;
            }
            if (hasFoliage)
                habitat.foliageTiles++;
            if (hasShade)
                habitat.shadeTiles++;
        }
        return habitat;
    }
} // namespace OpenRCT2::Zoo
