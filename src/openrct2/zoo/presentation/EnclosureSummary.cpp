/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EnclosureSummary.h"

#include "../../Context.h"
#include "../../entity/EntityList.h"
#include "../../object/ObjectManager.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../care/WaterSupply.h"
#include "../entity/Animal.h"
#include "../lifecycle/Lifecycle.h"

#include <algorithm>
#include <limits>
#include <span>

namespace OpenRCT2::Zoo
{
    namespace
    {
        bool Contains(const std::vector<TileCoordsXY>& sortedTiles, const TileCoordsXY& tile)
        {
            return std::binary_search(sortedTiles.begin(), sortedTiles.end(), tile, TileOrder{});
        }

        // The tile centres' mean, or the nearest enclosure tile's centre when that point is outside.
        CoordsXY ViewCentreXY(const std::vector<TileCoordsXY>& tiles)
        {
            int64_t sumX = 0;
            int64_t sumY = 0;
            for (const auto& tile : tiles)
            {
                const auto centre = tile.toCoordsXY().toTileCentre();
                sumX += centre.x;
                sumY += centre.y;
            }
            const auto count = static_cast<int64_t>(tiles.size());
            const CoordsXY centroid{ static_cast<int32_t>(sumX / count), static_cast<int32_t>(sumY / count) };
            if (Contains(tiles, TileCoordsXY(centroid)))
                return centroid;

            CoordsXY best{};
            auto bestDistance = std::numeric_limits<int64_t>::max();
            for (const auto& tile : tiles)
            {
                const auto centre = tile.toCoordsXY().toTileCentre();
                const int64_t dx = centre.x - centroid.x;
                const int64_t dy = centre.y - centroid.y;
                const auto distance = dx * dx + dy * dy;
                if (distance < bestDistance)
                {
                    bestDistance = distance;
                    best = centre;
                }
            }
            return best;
        }

        // The pen's troughs (D-2105): how many, and the lowest level as a percentage of a full one.
        void SummariseTroughs(EnclosureSummary& summary, std::span<const TroughLevel> levels, const std::vector<TileCoordsXY>& tiles)
        {
            for (const auto& trough : levels)
            {
                if (!Contains(tiles, trough.tile))
                    continue;
                summary.troughs++;
                const auto level = std::min<uint32_t>(trough.level, kTroughCapacityDrinks);
                const auto percent = static_cast<uint8_t>(level * 100 / kTroughCapacityDrinks);
                summary.lowestTroughPercent = std::min(summary.lowestTroughPercent.value_or(percent), percent);
            }
        }

        const AnimalObject* LoadedSpecies(ObjectEntryIndex index)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        }
    } // namespace

    std::optional<EnclosureSummary> SummariseEnclosure(GameState_t& gameState, EnclosureId id, const SpeciesLookup& species)
    {
        const auto lookUp = species ? species : SpeciesLookup(LoadedSpecies);
        const auto* enclosure = GetZooState(gameState).enclosures.get(id);
        if (enclosure == nullptr || enclosure->tiles.empty())
            return std::nullopt;

        EnclosureSummary summary;
        summary.id = id;
        summary.tileCount = enclosure->tiles.size();
        summary.foodStock = enclosure->foodStock;
        summary.views = enclosure->stats.views;
        if (enclosure->stats.views > 0)
            summary.meanViewSatisfaction = enclosure->stats.satisfactionSum / static_cast<int32_t>(enclosure->stats.views);

        uint32_t welfareSum = 0;
        for (const auto* animal : EntityList<Animal>())
        {
            if (animal->enclosure != id)
                continue;
            summary.animals.push_back(animal->id);
            welfareSum += animal->welfare;
            summary.encountersToday += animal->encountersToday;
            const auto* object = lookUp(animal->speciesIndex);
            if (animal->lifeStage(object) == LifeStage::juvenile)
                summary.juveniles++;
            if (object != nullptr)
            {
                const auto& wants = object->getSpecies();
                summary.spacePerAnimalWanted = std::max(summary.spacePerAnimalWanted, wants.spacePerAnimal);
                summary.enrichmentWanted = std::max(summary.enrichmentWanted, wants.enrichmentWanted);
                if (wants.encounter.has_value())
                    summary.encountersComfortable += wants.encounter->dailyPerAnimal;
            }
        }
        std::sort(summary.animals.begin(), summary.animals.end());
        if (!summary.animals.empty())
            summary.meanWelfare = static_cast<uint8_t>(welfareSum / summary.animals.size());
        summary.capacity = PenCapacity(static_cast<uint32_t>(summary.tileCount), summary.spacePerAnimalWanted);
        summary.breedingAllowed = enclosure->breedingAllowed;

        if (const auto* habitat = GetZooState(gameState).findHabitat(id); habitat != nullptr)
        {
            summary.waterSources = uint32_t{ habitat->troughs } + habitat->waterTiles;
            summary.enrichmentItems = habitat->enrichmentItems;
            summary.hasKiosk = !habitat->kiosks.empty();
        }

        SummariseTroughs(summary, GetZooState(gameState).troughLevels, enclosure->tiles);

        const auto centre = ViewCentreXY(enclosure->tiles);
        summary.viewCentre = { centre, TileElementHeight(centre) };
        return summary;
    }
} // namespace OpenRCT2::Zoo
