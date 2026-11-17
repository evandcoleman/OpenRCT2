/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../object/ObjectTypes.h"
#include "../../world/Location.hpp"
#include "../ZooIdentifiers.h"

#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace OpenRCT2::Zoo
{
    struct Enclosure;
    class IEnclosureMapView;

    // Small scenery tags the zoo understands (object.json root "tags", D-1003).
    constexpr std::string_view kWaterTag = "water";
    constexpr std::string_view kEnrichmentTag = "enrichment";
    constexpr std::string_view kFoliageTag = "foliage";

    // Where an animal stands to drink, and which way it faces while it does.
    struct DrinkPoint
    {
        TileCoordsXY source; // the water tile or the trough's tile
        CoordsXY spot;
        Direction facing{};

        bool operator==(const DrinkPoint&) const = default;
    };

    // How many of an enclosure's tiles have one terrain surface.
    struct SurfaceTileCount
    {
        ObjectEntryIndex surface{ kObjectEntryIndexNull };
        uint16_t tiles{};

        bool operator==(const SurfaceTileCount&) const = default;
    };

    /**
     * What an enclosure offers its animals, read from the map: water (flooded tiles or scenery
     * tagged "water"), enrichment (scenery tagged "enrichment"), and since M5 its terrain and
     * foliage (tiles holding scenery tagged "foliage"). Derived state: rebuilt after every
     * enclosure recompute (which follows any executed action and every load), never saved.
     */
    struct EnclosureHabitat
    {
        EnclosureId id;
        uint16_t tiles{};
        uint16_t foliageTiles{};               // tiles with at least one foliage item
        std::vector<SurfaceTileCount> surfaces; // sorted by surface index
        uint16_t waterTiles{};
        uint16_t troughs{};
        uint16_t enrichmentItems{};
        std::vector<DrinkPoint> drinkPoints; // enclosure tile order, water tiles before scenery on a tile

        [[nodiscard]] bool hasWater() const
        {
            return !drinkPoints.empty();
        }
        bool operator==(const EnclosureHabitat&) const = default;
    };

    // True when the loaded small scenery object at `entryIndex` carries `tag`.
    using SceneryTagLookup = std::function<bool(ObjectEntryIndex entryIndex, std::string_view tag)>;

    // Looks the tag up in the context's object manager.
    bool LoadedSceneryHasTag(ObjectEntryIndex entryIndex, std::string_view tag);

    // Scans the live map tiles of `enclosure`. Ghost elements are ignored.
    [[nodiscard]] EnclosureHabitat ScanHabitat(
        const Enclosure& enclosure, const IEnclosureMapView& map, const SceneryTagLookup& hasTag);
} // namespace OpenRCT2::Zoo
