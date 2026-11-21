/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../ZooIdentifiers.h"
#include "../ZooState.h"
#include "../enclosure/ExhibitKind.h"
#include "../object/AnimalObject.h"
#include "../welfare/Compatibility.h"
#include "../welfare/WelfareTargets.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    struct EnclosureHabitat;

    // One thing a species wants of its home (habitat info, D-3490). The window turns each into a line of text.
    enum class HabitatNeed : uint8_t
    {
        terrain,     // the preferred surface: `surface`, `have` = percent of tiles that have it
        foliage,     // `wanted` and `have` are percents of tiles with foliage
        shade,       // `wanted` and `have` are percents of tiles in shade (foliage counts)
        water,       // `wanted` is a WaterWanted, `have` a WaterHave
        deepWater,   // a pool species: `wanted` deep tiles at least, `have` deep tiles
        dryLand,     // a pool species: dry land between `wanted` and `wantedMax` percent, `have` percent
        group,       // `wanted` to `wantedMax` of its own kind, `have` in the pen
        penMates,    // pen: `species` lists residents it cannot live with. Card: `species` lists those it can (`anyone`)
        exhibitKind, // `kinds` it lives in, `haveKind` the pen's
    };

    enum class WaterWanted : uint8_t
    {
        none,      // needs no water
        anySource, // a trough or a flooded tile
        flooded,   // a flooded tile; a trough only half satisfies it
    };

    enum class WaterHave : uint8_t
    {
        none,
        trough,
        flooded,
    };

    // Whether the pen gives the species what the row asks. `target` is the species card, which has no pen to compare.
    enum class NeedMark : uint8_t
    {
        met,
        unmet,
        target,
    };

    struct HabitatNeedRow
    {
        HabitatNeed need{};
        NeedMark mark{ NeedMark::target };
        uint16_t wanted{};
        uint16_t wantedMax{};
        uint16_t have{};
        std::string surface;                 // terrain: the surface object's identifier
        std::vector<ObjectEntryIndex> species; // penMates
        bool anyone{};                       // penMates on a card: it mixes with every species
        std::vector<ExhibitKind> kinds;      // exhibitKind
        ExhibitKind haveKind{ ExhibitKind::pen };

        bool operator==(const HabitatNeedRow&) const = default;
    };

    /**
     * The rows for one species in one pen. Every verdict comes from the functions the welfare scoring uses
     * (HabitatScore.h, Compatibility.h), so a row is met exactly when its part of the score is full. `residents` is the
     * pen's census (SpeciesHeadcount of that enclosure); `species` is the species the rows are for. A need the species
     * does not have gets no row.
     */
    [[nodiscard]] std::vector<HabitatNeedRow> DescribePenNeeds(
        const EnclosureHabitat& habitat, ObjectEntryIndex species, const HabitatPreferences& prefs,
        ObjectEntryIndex preferredSurfaceIndex, std::span<const SpeciesHeadcount> residents,
        const CompatibilityLookup& compatible);

    /**
     * The species card: the same needs as targets, every row `target`. `others` are the species the card may name
     * as pen-mates; the card lists those `species` can live with (tank species are skipped).
     */
    [[nodiscard]] std::vector<HabitatNeedRow> DescribeSpeciesTargets(
        const HabitatPreferences& prefs, ObjectEntryIndex species, std::span<const ObjectEntryIndex> others,
        const SpeciesLookup& lookup);

    struct SpeciesHabitatNeeds
    {
        ObjectEntryIndex species{ kObjectEntryIndexNull };
        uint16_t animals{};
        std::vector<HabitatNeedRow> rows;
    };

    /**
     * What the pen window's Habitat tab shows: each species housed in `id` with its rows, in species index order.
     * Empty for an unknown pen or one with no animals. Empty lookups use the context's loaded objects.
     */
    [[nodiscard]] std::vector<SpeciesHabitatNeeds> DescribeEnclosureNeeds(
        GameState_t& gameState, EnclosureId id, const SpeciesLookup& species = {}, const SurfaceIndexLookup& surfaces = {});
} // namespace OpenRCT2::Zoo
