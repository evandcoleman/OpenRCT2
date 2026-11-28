/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "PlacementCheck.h"

#include "../../localisation/StringIds.h"
#include "../ZooState.h"
#include "../welfare/Compatibility.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // The detector stops at the first problem its fill meets, so an open field next to a
        // path reports pathInside. The message is chosen from the clicked tile instead.
        StringId NotEnclosedMessage(const IEnclosureMapView& map, const TileCoordsXY& tile, RegionReason reason)
        {
            const auto contents = map.contents(tile);
            if (contents.lowestPathZ.has_value() || contents.hasTrack || contents.hasEntrance)
                return STR_ZOO_ENCLOSURE_HAS_PATH;
            if (reason == RegionReason::tooLarge)
                return STR_ZOO_ENCLOSURE_TOO_LARGE;
            return STR_ZOO_AREA_NOT_ENCLOSED;
        }

        StringId NeededKindMessage(const HabitatPreferences& species)
        {
            switch (species.exhibitKinds.empty() ? ExhibitKind::pen : species.exhibitKinds.front())
            {
                case ExhibitKind::water:
                    return STR_ZOO_NEEDS_WATER_EXHIBIT;
                case ExhibitKind::aviary:
                    return STR_ZOO_NEEDS_AVIARY;
                case ExhibitKind::tank:
                    return STR_ZOO_LIVES_IN_AQUARIUM; // never detected on the map (M24, D-3405)
                default:
                    return STR_ZOO_NEEDS_PEN_EXHIBIT;
            }
        }
    } // namespace

    PlacementCheck CheckAnimalPlacement(
        const IEnclosureMapView& map, const TileCoordsXY& tile, const DetectorOptions& options, const PlacementSpecies& species)
    {
        auto region = DetectRegion(map, tile, options);
        if (!region.enclosed)
            return { false, NotEnclosedMessage(map, tile, region.reason), kStringIdNone, {} };
        // The wrong sort of exhibit (M21, D-3105): the message names the kind the species does live in.
        if (species.species != nullptr && !species.species->acceptsKind(region.kind))
            return { false, NeededKindMessage(*species.species), kStringIdNone, {} };
        // A fence weaker than the species needs is open to it: it would walk straight out (D-1406).
        if (species.species != nullptr && species.species->barrierStrength > options.minBarrierStrength)
        {
            auto strong = options;
            strong.minBarrierStrength = species.species->barrierStrength;
            if (!DetectRegion(map, tile, strong).enclosed)
                return { false, StringId{ STR_ZOO_FENCE_TOO_WEAK }, kStringIdNone, {} };
        }
        // A swimmer crosses a water moat, so only walls and dry moats keep it (D-3738).
        if (species.canSwim && options.moats == MoatMode::blockAll)
        {
            auto swimmersCross = options;
            swimmersCross.moats = MoatMode::blockDryOnly;
            if (!DetectRegion(map, tile, swimmersCross).enclosed)
                return { false, StringId{ STR_ZOO_FENCE_TOO_WEAK }, kStringIdNone, {} };
        }
        const bool clashes = species.species != nullptr
            && std::any_of(species.residents.begin(), species.residents.end(), [&species](const HabitatPreferences* resident) {
                   return resident != nullptr && !AreCompatible(*species.species, *resident);
               });
        return { true, kStringIdNone, clashes ? StringId{ STR_ZOO_INCOMPATIBLE_SPECIES } : kStringIdNone, std::move(region.tiles) };
    }

    PlacementSpecies SpeciesPlacementAt(
        const ZooState& zoo, const TileCoordsXY& tile, ObjectEntryIndex species, const SpeciesLookup& lookup)
    {
        PlacementSpecies result;
        const auto* placed = lookup(species);
        if (placed == nullptr)
            return result;
        result.species = &placed->getSpecies().habitat;
        result.canSwim = placed->getSpecies().canSwim();
        const auto enclosure = zoo.enclosures.findByTile(tile);
        if (!enclosure.has_value())
            return result;
        for (const auto& count : CountAnimalsBySpecies())
        {
            if (count.enclosure != *enclosure)
                continue;
            if (const auto* resident = lookup(count.species))
                result.residents.push_back(&resident->getSpecies().habitat);
        }
        return result;
    }

    std::vector<ObjectEntryIndex> MapPlacementSpecies(
        size_t count, const SpeciesLookup& lookup, const std::function<bool(ObjectEntryIndex)>& isAvailable)
    {
        std::vector<ObjectEntryIndex> listed;
        for (size_t i = 0; i < count; i++)
        {
            const auto index = static_cast<ObjectEntryIndex>(i);
            const auto* species = lookup(index);
            if (species != nullptr && !species->getSpecies().aquarium.has_value() && isAvailable(index))
                listed.push_back(index);
        }
        return listed;
    }
} // namespace OpenRCT2::Zoo
