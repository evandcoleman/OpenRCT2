/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EncounterKiosk.h"

#include "../../Context.h"
#include "../../entity/EntityList.h"
#include "../../object/ObjectManager.h"
#include "../../world/Map.h"
#include "../care/Care.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/Animal.h"
#include "../object/AnimalObject.h"
#include "../welfare/Habitat.h"

#include <algorithm>
#include <map>

namespace OpenRCT2::Zoo
{
    std::vector<EncounterKiosk> FindKiosks(const Enclosure& enclosure, const IEnclosureMapView& map)
    {
        std::vector<EncounterKiosk> kiosks;
        for (const auto& viewEdge : enclosure.viewEdges)
        {
            // The view edge names the path tile and its edge facing the pen; the hatch stands on that edge, on either
            // tile's side.
            const TileCoordsXY pathTile{ viewEdge.pathTile.x, viewEdge.pathTile.y };
            const auto penTile = pathTile + TileDirectionDelta[viewEdge.edge];
            const auto towardPath = DirectionReverse(viewEdge.edge);
            std::optional<int32_t> hatchZ;
            for (const auto& wall : BarriersOnEdge(map, penTile, towardPath))
            {
                if (wall.isEncounterKiosk && !wall.isDoor)
                    hatchZ = std::min(hatchZ.value_or(wall.baseZ), wall.baseZ);
            }
            if (!hatchZ.has_value())
                continue;
            kiosks.push_back({ { penTile, *hatchZ, towardPath }, viewEdge.pathTile, EdgeStandingSpot(penTile, towardPath),
                               towardPath });
        }
        std::sort(kiosks.begin(), kiosks.end(), [](const auto& a, const auto& b) { return a.key < b.key; });
        return kiosks;
    }

    std::optional<KioskOffer> LeadingOffer(std::span<const PenAnimal> pen)
    {
        struct Tally
        {
            uint32_t count{};
            EncounterSpec spec;
        };
        std::map<ObjectEntryIndex, Tally> bySpecies; // ordered: the lowest species index wins a tie
        for (const auto& animal : pen)
        {
            if (!animal.encounter.has_value() || !IsEligibleServer(animal.candidate))
                continue;
            auto& tally = bySpecies[animal.species];
            tally.count++;
            tally.spec = *animal.encounter;
        }
        const auto lead = std::max_element(bySpecies.begin(), bySpecies.end(), [](const auto& a, const auto& b) {
            return a.second.count < b.second.count;
        });
        if (lead == bySpecies.end())
            return std::nullopt;
        return KioskOffer{ lead->first, lead->second.spec.kind, lead->second.spec.price };
    }

    ServerCandidate ServerCandidateOf(const Animal& animal, const AnimalSpecies& species)
    {
        ServerCandidate candidate;
        candidate.id = animal.id.ToUnderlying();
        candidate.welfare = animal.welfare;
        candidate.encountersToday = animal.encountersToday;
        candidate.isHoused = animal.isHoused();
        candidate.hasCondition = animal.condition != AnimalCondition::none;
        candidate.isInCare = animal.isInCare();
        candidate.isFlying = animal.state == AnimalState::flying;
        // A swimmer that is not yet serving is ruled out. An animal already serving swims through a pool on its way to the
        // hatch's spot (a hippo's route across its own exhibit): that must not shut the kiosk and abort its own session (D-3657).
        candidate.isSwimming = animal.anim == AnimalAnimation::swim && species.canSwim() && !animal.isInEncounter();
        return candidate;
    }

    std::optional<KioskOffer> PenOffer(EnclosureId id)
    {
        auto* context = GetContext();
        if (context == nullptr)
            return std::nullopt;
        auto& objects = context->GetObjectManager();
        std::vector<PenAnimal> pen;
        for (const auto* animal : EntityList<Animal>())
        {
            if (animal->enclosure != id)
                continue;
            const auto* species = objects.GetLoadedObject<AnimalObject>(animal->speciesIndex);
            if (species == nullptr)
                continue;
            pen.push_back({ animal->speciesIndex, species->getSpecies().encounter, ServerCandidateOf(*animal, species->getSpecies()) });
        }
        return LeadingOffer(pen);
    }
} // namespace OpenRCT2::Zoo
