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
#include "../object/AnimalObject.h"
#include "Lifecycle.h"
#include "PopulationLimits.h"

#include <optional>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    /**
     * The game side of the lifecycle rules (D-1901): reads and writes Animal entities, in entity list order.
     *
     * After a load (D-1903). In a park saved before M9 (`legacyPark`), every animal of a species with a lifecycle
     * becomes a young adult with its placement lifespan, and sexes alternate in list order within each
     * (pen, species), female first, so no randomness is drawn. Otherwise loaded values are kept but put back in
     * range for the species: a pregnancy is clamped to the gestation, a litter to the species' largest, a
     * cooldown to its interval, and only females are pregnant. Animals of a species without a lifecycle have it
     * cleared.
     */
    void SanitiseLifecycleOnLoad(GameState_t& gameState, const SpeciesLookup& speciesLookup, bool legacyPark);

    struct Animal;

    // The sex a new animal of `species` joining `pen` gets: the rarer one there, female on a tie (D-1904).
    [[nodiscard]] AnimalSex SexForNewcomer(EnclosureId pen, ObjectEntryIndex species);
    // A bought animal: a young adult (age = maturity) with its placement lifespan. Without a lifecycle only the sex is set.
    void GiveYoungAdultLifecycle(Animal& animal, const std::optional<LifecycleParams>& lifecycle, AnimalSex sex);

    /**
     * The one way an animal dies (D-1906): a news item `news` naming its species (formatted with the species name),
     * then removal, which takes any pregnancy with it, counted in lifecycleTotals.deaths. Old age uses
     * STR_ZOO_NEWS_ANIMAL_DIED; illness its own text (M11).
     */
    void RemoveDeadAnimal(GameState_t& gameState, Animal& animal, const AnimalObject* species, StringId news);
    // The same news item and removal, not counted as a death (an escapee taken to a sanctuary, M11).
    void RemoveAnimalWithNews(GameState_t& gameState, Animal& animal, const AnimalObject* species, StringId news);

    struct LifecycleDayResult
    {
        uint32_t births{};
        uint32_t deaths{};
        uint32_t conceptions{};

        [[nodiscard]] bool changedPopulation() const
        {
            return births > 0 || deaths > 0;
        }
    };

    /**
     * The daily pass (D-1901), run by ZooModule at the start of each day: every animal in entity list order goes
     * through AdvanceLifecycleDay with ScenarioRand; then the updated fields are written back, the dead are
     * removed, each with a news item (D-1906), and each litter is born where its mother stands, with a news item. An animal of a species with a lifecycle whose own is still unset
     * (spawned directly, or a species that gained a lifecycle) first becomes a young adult of the rarer sex.
     * `breedingEnabled` false holds every pen's breeding off.
     */
    LifecycleDayResult RunLifecycleDay(
        GameState_t& gameState, const SpeciesLookup& speciesLookup, const PopulationLimits& limits, bool breedingEnabled);
} // namespace OpenRCT2::Zoo
