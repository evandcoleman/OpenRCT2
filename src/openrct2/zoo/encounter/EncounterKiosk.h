/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Money.hpp"
#include "../../object/ObjectTypes.h"
#include "../../world/Location.hpp"
#include "../ZooIdentifiers.h"
#include "EncounterRules.h"
#include "EncounterSpec.h"

#include <compare>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace OpenRCT2::Zoo
{
    struct Animal;
    struct AnimalSpecies;
    struct Enclosure;
    class IEnclosureMapView;

    // The wall object tag that makes a wall an encounter hatch (M23, D-3302).
    constexpr std::string_view kEncounterTag = "encounter";

    /**
     * Which hatch: the pen tile it faces out of, the pen tile's edge it stands on (towards the path), and the wall's
     * base z. The same wall gives the same key whichever tile it is attached to (D-3324).
     */
    struct KioskKey
    {
        TileCoordsXY tile;
        int32_t z{};
        Direction edge{};

        bool operator==(const KioskKey&) const = default;
        [[nodiscard]] bool operator<(const KioskKey& other) const
        {
            if (tile.y != other.tile.y)
                return tile.y < other.tile.y;
            if (tile.x != other.tile.x)
                return tile.x < other.tile.x;
            return z != other.z ? z < other.z : edge < other.edge;
        }
    };

    /**
     * An encounter hatch on a closed pen's fence ring (M23, D-3303). Derived from the map with the pen, never saved.
     * `pathTile` is the footpath guests queue on (a ViewEdge's path tile, z in land steps); `spot` is where the serving
     * animal stands, the pen tile across the edge a quarter tile in from the fence (the trough drink-point rule);
     * `facing` is the direction from the spot towards the path.
     */
    struct EncounterKiosk
    {
        KioskKey key;
        TileCoordsXYZ pathTile;
        CoordsXY spot;
        Direction facing{};

        bool operator==(const EncounterKiosk&) const = default;
    };

    /**
     * The hatches on `enclosure`'s view edges, sorted by key, at most one per pen tile edge. A hatch counts when it
     * stands on the edge between a pen tile and the footpath beside it (on either tile's side), holds animals in, and
     * is not a door. A hatch anywhere else is just a fence. Pure: depends only on the view.
     */
    [[nodiscard]] std::vector<EncounterKiosk> FindKiosks(const Enclosure& enclosure, const IEnclosureMapView& map);

    // What an open kiosk sells: the leading eligible species' kind and price (D-3304).
    struct KioskOffer
    {
        ObjectEntryIndex species{ kObjectEntryIndexNull };
        EncounterKind kind{ EncounterKind::feed };
        money64 price{};

        bool operator==(const KioskOffer&) const = default;
    };

    // An animal in the pen, as the offer sees it.
    struct PenAnimal
    {
        ObjectEntryIndex species{ kObjectEntryIndexNull };
        std::optional<EncounterSpec> encounter; // the species' block; none: it has no encounters
        ServerCandidate candidate;
    };

    /**
     * The offer of a pen whose kiosk is open, or nothing when it is closed (D-3303). Only eligible animals
     * (D-3311) of a species with an encounter block count; the leading species is the one with most of them, then
     * the lowest species index. Pure.
     */
    [[nodiscard]] std::optional<KioskOffer> LeadingOffer(std::span<const PenAnimal> pen);

    // `animal`, of `species`, as a serving candidate (D-3311). It is swimming only in the swim slot as a swimmer: a wader
    // shows its wade pose in that slot, standing in shallows, and still serves (D-3652).
    [[nodiscard]] ServerCandidate ServerCandidateOf(const Animal& animal, const AnimalSpecies& species);

    // The offer of enclosure `id`'s kiosks right now, from its animals; nothing when closed or the pen is unknown.
    [[nodiscard]] std::optional<KioskOffer> PenOffer(EnclosureId id);
} // namespace OpenRCT2::Zoo
