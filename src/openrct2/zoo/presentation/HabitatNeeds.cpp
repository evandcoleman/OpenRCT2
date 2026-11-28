/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "HabitatNeeds.h"

#include "../../Context.h"
#include "../../object/ObjectManager.h"
#include "../welfare/Habitat.h"
#include "../welfare/HabitatScore.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr uint32_t kPercent = 100;

        uint16_t Percent(uint32_t tiles, uint32_t of)
        {
            return of == 0 ? 0 : static_cast<uint16_t>(std::min<uint32_t>(tiles * kPercent / of, kPercent));
        }

        NeedMark Mark(bool isMet)
        {
            return isMet ? NeedMark::met : NeedMark::unmet;
        }

        bool IsFull(uint8_t score)
        {
            return score == kFullScore;
        }

        uint16_t SurfaceShare(const EnclosureHabitat& habitat, ObjectEntryIndex surface)
        {
            const auto it = std::find_if(
                habitat.surfaces.begin(), habitat.surfaces.end(), [surface](const SurfaceTileCount& c) { return c.surface == surface; });
            return it == habitat.surfaces.end() ? uint16_t{ 0 } : Percent(it->tiles, habitat.tiles);
        }

        WaterWanted WantedWater(const HabitatPreferences& prefs)
        {
            if (!prefs.needsWater)
                return WaterWanted::none;
            return prefs.needsFloodedWater ? WaterWanted::flooded : WaterWanted::anySource;
        }

        WaterHave HaveWater(const EnclosureHabitat& habitat)
        {
            if (habitat.waterTiles > 0)
                return WaterHave::flooded;
            return habitat.troughs > 0 ? WaterHave::trough : WaterHave::none;
        }

        HabitatNeedRow Row(HabitatNeed need, NeedMark mark, uint16_t wanted = 0, uint16_t have = 0, uint16_t wantedMax = 0)
        {
            HabitatNeedRow row;
            row.need = need;
            row.mark = mark;
            row.wanted = wanted;
            row.wantedMax = wantedMax;
            row.have = have;
            return row;
        }

        // The needs that only depend on the species, in window order; `penMark` supplies each row's verdict (the card
        // passes nothing and every row stays a target) and `have` its pen value.
        struct PenView
        {
            const EnclosureHabitat* habitat{};
            ObjectEntryIndex surface{ kObjectEntryIndexNull };
        };

        void AddTerrain(std::vector<HabitatNeedRow>& rows, const HabitatPreferences& prefs, const PenView& pen)
        {
            if (prefs.preferredSurface.empty())
                return;
            auto row = Row(HabitatNeed::terrain, NeedMark::target);
            row.surface = prefs.preferredSurface;
            if (pen.habitat != nullptr)
            {
                row.have = SurfaceShare(*pen.habitat, pen.surface);
                row.mark = Mark(SurfaceScore(*pen.habitat, prefs, pen.surface) >= kSurfaceMetScore);
            }
            rows.push_back(std::move(row));
        }

        void AddCover(std::vector<HabitatNeedRow>& rows, const HabitatPreferences& prefs, const PenView& pen)
        {
            // A shade species is scored on its shade alone against the larger of its wants, so it gets one row.
            const bool isShade = prefs.shadeShare > 0;
            if (!isShade && prefs.foliagePercent == 0)
                return;
            auto row = Row(
                isShade ? HabitatNeed::shade : HabitatNeed::foliage, NeedMark::target,
                isShade ? WantedShadeShare(prefs) : prefs.foliagePercent);
            if (pen.habitat != nullptr)
            {
                row.have = Percent(isShade ? pen.habitat->shadeTiles : pen.habitat->foliageTiles, pen.habitat->tiles);
                row.mark = Mark(IsFull(FoliageScore(*pen.habitat, prefs)));
            }
            rows.push_back(std::move(row));
        }

        void AddWater(std::vector<HabitatNeedRow>& rows, const HabitatPreferences& prefs, const PenView& pen)
        {
            if (prefs.water.has_value())
            {
                const auto& needs = *prefs.water;
                auto deep = Row(HabitatNeed::deepWater, NeedMark::target, needs.minDeepTiles);
                auto land = Row(HabitatNeed::dryLand, NeedMark::target, needs.landShareMin, 0, needs.landShareMax);
                if (pen.habitat != nullptr)
                {
                    deep.have = pen.habitat->deepWaterTiles;
                    deep.mark = Mark(IsFull(PoolDepthScore(*pen.habitat, needs)));
                    land.have = DryLandPercent(*pen.habitat);
                    land.mark = Mark(IsFull(PoolLandScore(*pen.habitat, needs)));
                }
                rows.push_back(std::move(deep));
                rows.push_back(std::move(land));
                return;
            }
            auto row = Row(HabitatNeed::water, NeedMark::target, static_cast<uint16_t>(WantedWater(prefs)));
            if (pen.habitat != nullptr)
            {
                row.have = static_cast<uint16_t>(HaveWater(*pen.habitat));
                row.mark = Mark(IsFull(WaterScore(*pen.habitat, prefs)));
            }
            rows.push_back(std::move(row));
        }

        void AddKinds(std::vector<HabitatNeedRow>& rows, const HabitatPreferences& prefs, const PenView& pen)
        {
            auto row = Row(HabitatNeed::exhibitKind, NeedMark::target);
            row.kinds = prefs.exhibitKinds;
            if (pen.habitat != nullptr)
            {
                row.haveKind = pen.habitat->kind;
                row.mark = Mark(prefs.acceptsKind(pen.habitat->kind));
            }
            rows.push_back(std::move(row));
        }

        uint32_t HeadcountOf(std::span<const SpeciesHeadcount> residents, ObjectEntryIndex species)
        {
            uint32_t own = 0;
            for (const auto& resident : residents)
                if (resident.species == species)
                    own += resident.animals;
            return own;
        }

        // The species in the pen it cannot live with: the same pairs SocialTarget counts against it.
        std::vector<ObjectEntryIndex> IncompatibleResidents(
            std::span<const SpeciesHeadcount> residents, ObjectEntryIndex species, const CompatibilityLookup& compatible)
        {
            std::vector<ObjectEntryIndex> out;
            for (const auto& resident : residents)
            {
                if (resident.species == species || resident.animals == 0 || compatible(species, resident.species))
                    continue;
                if (std::find(out.begin(), out.end(), resident.species) == out.end())
                    out.push_back(resident.species);
            }
            std::sort(out.begin(), out.end());
            return out;
        }

        const AnimalObject* LoadedSpecies(ObjectEntryIndex index)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        }
    } // namespace

    std::vector<HabitatNeedRow> DescribePenNeeds(
        const EnclosureHabitat& habitat, ObjectEntryIndex species, const HabitatPreferences& prefs,
        ObjectEntryIndex preferredSurfaceIndex, std::span<const SpeciesHeadcount> residents,
        const CompatibilityLookup& compatible)
    {
        const PenView pen{ &habitat, preferredSurfaceIndex };
        std::vector<HabitatNeedRow> rows;
        AddTerrain(rows, prefs, pen);
        AddCover(rows, prefs, pen);
        AddWater(rows, prefs, pen);

        if (prefs.groupMin > 0)
        {
            const auto own = HeadcountOf(residents, species);
            rows.push_back(Row(
                HabitatNeed::group, Mark(IsFull(GroupScore(own, prefs.groupMin, prefs.groupMax))), prefs.groupMin,
                static_cast<uint16_t>(std::min<uint32_t>(own, UINT16_MAX)), prefs.groupMax));
        }

        auto mates = Row(HabitatNeed::penMates, NeedMark::met);
        mates.species = IncompatibleResidents(residents, species, compatible);
        mates.mark = Mark(mates.species.empty());
        rows.push_back(std::move(mates));

        AddKinds(rows, prefs, pen);
        return rows;
    }

    std::vector<HabitatNeedRow> DescribeSpeciesTargets(
        const HabitatPreferences& prefs, ObjectEntryIndex species, std::span<const ObjectEntryIndex> others,
        const SpeciesLookup& lookup)
    {
        const PenView card;
        std::vector<HabitatNeedRow> rows;
        AddTerrain(rows, prefs, card);
        AddCover(rows, prefs, card);
        AddWater(rows, prefs, card);
        if (prefs.groupMin > 0)
            rows.push_back(Row(HabitatNeed::group, NeedMark::target, prefs.groupMin, 0, prefs.groupMax));

        auto mates = Row(HabitatNeed::penMates, NeedMark::target);
        mates.anyone = prefs.compatibilityGroups.empty() && !prefs.exclusive; // an exclusive species mixes with no one
        if (!mates.anyone)
        {
            for (const auto other : others)
            {
                const auto* object = lookup ? lookup(other) : nullptr;
                if (other == species || object == nullptr || object->getSpecies().isDisplayOnly())
                    continue;
                if (AreCompatible(prefs, object->getSpecies().habitat))
                    mates.species.push_back(other);
            }
        }
        rows.push_back(std::move(mates));

        AddKinds(rows, prefs, card);
        return rows;
    }

    std::vector<SpeciesHabitatNeeds> DescribeEnclosureNeeds(
        GameState_t& gameState, EnclosureId id, const SpeciesLookup& species, const SurfaceIndexLookup& surfaces)
    {
        const auto lookUp = species ? species : SpeciesLookup(LoadedSpecies);
        const auto surfaceIndex = surfaces ? surfaces : SurfaceIndexLookup(LoadedSurfaceIndex);
        const auto& zoo = GetZooState(gameState);
        const auto* habitat = zoo.findHabitat(id);
        if (habitat == nullptr)
            return {};

        std::vector<SpeciesHeadcount> residents;
        for (const auto& headcount : CountAnimalsBySpecies())
            if (headcount.enclosure == id)
                residents.push_back(headcount);

        const auto compatible = MakeCompatibilityLookup(lookUp);
        std::vector<SpeciesHabitatNeeds> out;
        for (const auto& resident : residents)
        {
            const auto* object = lookUp(resident.species);
            if (object == nullptr)
                continue;
            const auto& prefs = object->getSpecies().habitat;
            const auto surface = prefs.preferredSurface.empty() ? kObjectEntryIndexNull : surfaceIndex(prefs.preferredSurface);
            out.push_back(
                { resident.species, resident.animals,
                  DescribePenNeeds(*habitat, resident.species, prefs, surface, residents, compatible) });
        }
        return out;
    }
} // namespace OpenRCT2::Zoo
