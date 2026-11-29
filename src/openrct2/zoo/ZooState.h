/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../sim/SimModule.h"
#include "aquarium/AquariumState.h"
#include "care/Care.h"
#include "care/WaterSupply.h"
#include "enclosure/EnclosureRegistry.h"
#include "encounter/EncounterState.h"
#include "entity/AnimalHold.h"
#include "guest/AttractionGoals.h"
#include "guest/GuestViewHistory.h"
#include "guest/ViewCooldowns.h"
#include "staff/PatientAssignment.h"
#include "welfare/Habitat.h"
#include "welfare/HabitatScore.h"

#include <optional>
#include <vector>

namespace OpenRCT2::Zoo
{
    // What one species finds in one enclosure (M5): its habitat score and how at ease it is with the
    // other species there. Derived after every recompute, like the habitats; never saved.
    struct SpeciesWelfareTargets
    {
        EnclosureId enclosure;
        ObjectEntryIndex species{ kObjectEntryIndexNull };
        HabitatScore habitat;
        uint8_t social{ 255 };

        bool operator==(const SpeciesWelfareTargets&) const = default;
    };

    // Per-park feature switches (M8, D-1802), saved in zoo chunk schema 6.
    struct ZooFeatureFlags
    {
        // Ride construction, ride research and ride objectives are offered (PLAN 3). Off by default, so a zoo
        // park hides them; existing rides keep running either way.
        bool ridesEnabled{};
        // M18 review P1-B (D-2808, D-2825): only stalls with open art may be built or researched, because the machine
        // that started the scenario had no RCT2 graphics. Captured once, when a scenario starts, and saved with the
        // park, so the ride gate reads only synced state: every client and every replay decides as the host did.
        bool openArtOnly{};

        bool operator==(const ZooFeatureFlags&) const = default;
    };

    // Births, deaths and sales over the whole game (M9, saved from schema 7, D-1903).
    struct LifecycleTotals
    {
        uint32_t births{};
        uint32_t deaths{};
        uint32_t sales{};

        bool operator==(const LifecycleTotals&) const = default;
    };

    /**
     * All per-game zoo state. Lives in GameState_t::modules, so a new game or a load
     * starts from a fresh instance.
     */
    struct ZooState final : Sim::IModuleState
    {
        EnclosureRegistry enclosures;
        // Guests who viewed an enclosure recently and may not view it again yet (D-805).
        ViewCooldowns viewCooldowns;
        // What each guest in the park has viewed this visit, and its favourite species (D-1505).
        GuestViewHistory viewHistory;
        // The enclosure each guest is heading for (D-1502).
        AttractionGoals attractionGoals;

        // What each enclosure offers (water, enrichment), sorted by id. Derived from the map after
        // every recompute, so it is not saved (D-1003).
        std::vector<EnclosureHabitat> habitats;
        // Per (enclosure, species) habitat and social targets, sorted by enclosure then species (D-14xx).
        std::vector<SpeciesWelfareTargets> welfareTargets;
        // Guests frightened by an escaped animal, over the whole game (saved, D-1006).
        uint32_t guestsScared{};
        // Saved (schema 6, D-1802).
        ZooFeatureFlags features;
        // Saved (schema 7, D-1903).
        LifecycleTotals lifecycleTotals;
        // Set while loading a park whose zoo chunk predates schema 7: post-load gives its animals young-adult
        // lifecycles (D-1903). Never saved.
        bool lifecycleFromLegacyPark{};
        // Each trough's water, sorted by (x, y, z) (D-2105). Saved (schema 8).
        std::vector<TroughLevel> troughLevels;
        // Illnesses, injuries, treatments, illness deaths, recaptures and escapees removed (D-2104). Saved (schema 8).
        CareTotals careTotals;
        // Encounter kiosks at work, the guests served this visit and the totals (M23, D-3331). Saved (schema 11), and out of
        // the desync snapshot (D-2706).
        EncounterState encounters;
        // Every aquarium's tanks and their stock (M24, D-3417). Saved (schema 12), and out of the desync snapshot (D-2706).
        AquariumState aquariums;

        // Null when the enclosure is unknown or has not been scanned yet.
        [[nodiscard]] const EnclosureHabitat* findHabitat(EnclosureId id) const;
        // Null when the species has no housed animal in the enclosure, or it has not been scanned yet.
        [[nodiscard]] const SpeciesWelfareTargets* findWelfareTargets(EnclosureId id, ObjectEntryIndex species) const;

        // Who holds which animal (animal moves, D-3486). Never saved and out of the desync snapshot.
        std::vector<AnimalHold> animalHolds;
        // The vets' patients as worked out this tick, shared by every vet choosing on it (M29c). Never saved and out of
        // the desync snapshot: the memo only skips a search whose answer it already holds.
        std::optional<PatientAssignmentMemo> patientAssignments;

        // Set when an executed action may have changed fences or land; the next zoo tick
        // recomputes enclosures and clears it.
        bool enclosuresDirty{};
        // Set when a trough ran dry or was refilled from dry (D-2105); the next zoo tick rescans the habitats.
        bool habitatsDirty{};
    };

    ZooState& GetZooState(GameState_t& gameState);

    // How many animals live in one enclosure.
    struct EnclosureHeadcount
    {
        EnclosureId enclosure;
        uint16_t animals{};
    };

    // Housed animals per enclosure, sorted by enclosure id (unhoused animals are left out).
    std::vector<EnclosureHeadcount> CountAnimalsByEnclosure();

    // How many animals of one species live in one enclosure.
    struct SpeciesHeadcount
    {
        EnclosureId enclosure;
        ObjectEntryIndex species{ kObjectEntryIndexNull };
        uint16_t animals{};

        bool operator==(const SpeciesHeadcount&) const = default;
    };

    // Housed animals per (enclosure, species), sorted by enclosure then species.
    std::vector<SpeciesHeadcount> CountAnimalsBySpecies();
} // namespace OpenRCT2::Zoo
