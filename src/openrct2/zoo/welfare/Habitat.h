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
#include "../care/WaterSupply.h"
#include "../encounter/EncounterKiosk.h"
#include "../enclosure/ExhibitKind.h"

#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

namespace OpenRCT2
{
    struct SmallSceneryEntry;
}

namespace OpenRCT2::Zoo
{
    struct Enclosure;
    class IEnclosureMapView;

    // Small scenery tags the zoo understands (object.json root "tags", D-1003).
    constexpr std::string_view kWaterTag = "water";
    constexpr std::string_view kEnrichmentTag = "enrichment";
    constexpr std::string_view kFoliageTag = "foliage";
    // M21: scenery that gives shade without being foliage (a shade rock); foliage gives shade too.
    constexpr std::string_view kShadeTag = "shade";
    // A bird perches on small scenery tagged "perch": its top (clearance) is where the bird stands (M21, D-3109).
    constexpr std::string_view kPerchTag = "perch";
    // M21 (D-3106): water this deep (two land steps, world z) is a swimming pool, not a wading pond. The M17 pond is one
    // step, so the flamingo's pond is shallow and its scoring does not change.
    constexpr int32_t kDeepWaterDepthZ = 4 * kCoordsZStep;

    // Where an animal stands to drink, and which way it faces while it does.
    struct DrinkPoint
    {
        TileCoordsXY source; // the water tile or the trough's tile
        CoordsXY spot;
        Direction facing{};
        bool isTrough{};  // M11: a trough runs dry (D-2105); a flooded tile never does
        int32_t baseZ{};  // the trough element's base z, which with `source` keys its level

        bool operator==(const DrinkPoint&) const = default;
    };

    // Where an animal that may not enter water drinks from a flooded tile (D-3590): standing on the dry tile beside it,
    // facing the water. `source` is the water tile.
    using ShorePoint = DrinkPoint;

    // How many of an enclosure's tiles have one terrain surface.
    struct SurfaceTileCount
    {
        ObjectEntryIndex surface{ kObjectEntryIndexNull };
        uint16_t tiles{};

        bool operator==(const SurfaceTileCount&) const = default;
    };

    struct Perch
    {
        TileCoordsXY tile;
        int32_t z{}; // world z of the top of the perch

        bool operator==(const Perch&) const = default;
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
        uint16_t deepWaterTiles{}; // M21: flooded tiles at least kDeepWaterDepthZ deep
        uint16_t shadeTiles{};     // M21: tiles with foliage or a shade-tagged item
        ExhibitKind kind{ ExhibitKind::pen }; // M21: what the boundary makes the enclosure
        uint16_t troughs{};      // troughs holding water (M11: an empty one gives no water, D-2105)
        uint16_t emptyTroughs{}; // troughs that have run dry
        uint16_t enrichmentItems{};
        std::vector<Perch> perches; // M21: enclosure tile order
        std::vector<DrinkPoint> drinkPoints; // enclosure tile order, water tiles before scenery on a tile; no dry troughs
        std::vector<ShorePoint> shorePoints; // D-3590: for each flooded tile, each dry tile beside it; enclosure tile order
        std::vector<TroughLevel> troughLevels; // every trough in the pen, enclosure tile order, level as scanned
        std::vector<EncounterKiosk> kiosks;    // M23: the encounter hatches on its fence, sorted by key; derived, never saved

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

    /**
     * What one small scenery item gives the tile it stands on (habitat info, D-3491): `foliage` counts toward the
     * foliage share, `shade` toward the shade share.
     */
    struct SceneryCover
    {
        bool foliage{};
        bool shade{};

        bool operator==(const SceneryCover&) const = default;
    };

    // The cover of the loaded small scenery object at `entryIndex`.
    using SceneryCoverLookup = std::function<SceneryCover(ObjectEntryIndex entryIndex)>;

    /**
     * The cover of an object by its zoo tags: "foliage" gives foliage and shade, "shade" shade alone.
     */
    [[nodiscard]] SceneryCover CoverFromTags(bool tagFoliage, bool tagShade);

    /**
     * The cover of RCT2's own small scenery, which carries no zoo tags (D-3491). Vegetation is told apart by its
     * cursor, the way the viewport's see-through mode does: a tree (`treeDown` cursor and the isTree flag, which the
     * DAT loader sets above height 64 and the JSON objects declare) gives foliage and shade; a shrub (`treeDown`,
     * not a tree) or a flower (`flowerDown`) gives foliage only. Anything else, and anything with a zoo tag, none.
     */
    [[nodiscard]] SceneryCover ClassifyLegacyCover(const SmallSceneryEntry& entry);

    // Looks the cover up in the context's object manager: by tags when the object has any, else as RCT2 scenery.
    [[nodiscard]] SceneryCover LoadedSceneryCover(ObjectEntryIndex entryIndex);

    /**
     * Where an animal stands to face the edge of `penTile` towards `towardEdge`: a quarter tile in from the tile's centre
     * on that side (the drink-point rule). The serving animal at an encounter hatch stands here too (M23, D-3303).
     */
    [[nodiscard]] CoordsXY EdgeStandingSpot(const TileCoordsXY& penTile, Direction towardEdge);

    /**
     * Where an animal drinks from (and a keeper refills, M11) the trough on `trough` at `baseZ`: the first neighbour,
     * in direction order, inside the enclosure and reachable across an open edge, facing the trough; walled in on all
     * sides, the trough's own tile.
     */
    [[nodiscard]] DrinkPoint TroughDrinkPoint(
        const Enclosure& enclosure, const IEnclosureMapView& map, const TileCoordsXY& trough, int32_t baseZ);

    // Scans the live map tiles of `enclosure`. Ghost elements are ignored. `troughLevels` (sorted) gives each
    // trough's water: a dry one is no drink point and no water source; a trough with no record is full.
    [[nodiscard]] EnclosureHabitat ScanHabitat(
        const Enclosure& enclosure, const IEnclosureMapView& map, const SceneryTagLookup& hasTag,
        const SceneryCoverLookup& coverOf, std::span<const TroughLevel> troughLevels = {});
} // namespace OpenRCT2::Zoo
