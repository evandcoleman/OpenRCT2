/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../welfare/Welfare.h"
#include "HouseTheme.h"
#include "TankKind.h"

#include <cstdint>
#include <span>

namespace OpenRCT2::Zoo
{
    /**
     * Aquarium rules (M24, D-3403..D-3412). Pure integer functions with no game context and no randomness: the
     * aquarium state and the day pass build the inputs and apply what comes back.
     */

    // At most this many tanks in one aquarium (D-3404).
    constexpr uint8_t kMaxTanksPerAquarium = 6;
    // Water, food and den security of a fresh or serviced tank.
    constexpr uint8_t kTankFull = 255;

    // The largest load one animal of a tank species may have: the biggest tank's capacity.
    constexpr uint8_t kMaxTankSpeciesSize = 40;

    // What a species needs to live in a house display, from the `display` block of its object (D-3733), or the legacy
    // `aquarium` block of a tank species (D-3405).
    struct DisplaySpeciesTraits
    {
        DisplayKindSet kinds{};
        uint8_t size{ 1 };          // load units per animal
        TemperatureBands temperature{};
        uint8_t groupMin{ 1 };      // fewer than this and it is lonely
        uint8_t maxPerDisplay{};    // 0 means no limit beyond capacity
        bool escapeArtist{};
        // The house themes the species belongs in (D-3768); the Displays page lists a house's own species first. A tank
        // species of the legacy `aquarium` block is the aquarium theme's.
        HouseThemeSet themes{};
        // The species' icon as an image of its object (the list index); the Displays page draws it. A tank species'
        // icon is image 0.
        uint32_t icon{};
    };

    enum class StockRefusal : uint8_t
    {
        none,
        wrongKind,        // the species does not live in this kind of tank
        wrongTemperature, // the tank's water is outside the species' bands (D-3406)
        tankFull,         // the stock would pass the tank's capacity
        tooManyOfSpecies, // the species' maxPerDisplay would be passed (a second octopus)
    };

    // Whether `adding` more of a species fit in a tank of `kind` whose stock already loads `load` and holds `alreadyHere`
    // of that species. Checks in the order of StockRefusal, so the first broken rule is the reason.
    [[nodiscard]] StockRefusal CanStock(
        DisplayKind kind, uint32_t load, uint32_t alreadyHere, const DisplaySpeciesTraits& species, uint32_t adding);

    // Water quality a tank of `kind` loses in one day with this load (D-3404): the base rate, plus 16 x load / capacity
    // for every kind but the octopus den.
    [[nodiscard]] uint8_t DailyWaterDecay(DisplayKind kind, uint32_t load);
    // Food a tank loses in one day: 2 per load unit (D-3407).
    [[nodiscard]] uint32_t DailyFoodDecay(uint32_t load);
    // Den security an octopus den loses in one day (D-3408).
    constexpr uint8_t kDenSecurityDecayPerDay = 16;
    // `value` less `decay`, never below 0.
    [[nodiscard]] uint8_t Decayed(uint8_t value, uint32_t decay);

    // A tank's condition as its stock feels it.
    struct TankCondition
    {
        uint8_t water{ kTankFull };
        uint8_t food{ kTankFull };
    };
    // Below this water quality the stock's health suffers (D-3407).
    constexpr uint8_t kTankHealthyWater = 64;
    // A tank offers this much enrichment, whatever is in it (D-3407).
    constexpr uint8_t kTankEnrichment = 192;

    // The needs of one species' stock in a tank (D-3407). `fits` is the kind and temperature check; a tank species
    // can only be stocked where it fits, so it is false only for data that changed under a save.
    [[nodiscard]] AnimalNeeds TankNeeds(const TankCondition& tank, bool fits, uint32_t count, uint8_t groupMin);

    // A guest's batch visit in ticks (D-3403): clamp(384 + 128 x tanks + 96 x distinct species, 384, 1536).
    constexpr uint16_t kMinVisitTicks = 384;
    constexpr uint16_t kMaxVisitTicks = 1536;
    [[nodiscard]] uint16_t VisitTicks(uint32_t tanks, uint32_t distinctSpecies);

    // Satisfaction of a guest leaving after a visit (D-3411): the mean of the stocked tanks' view satisfaction x
    // 125/100 (glass, D-3111), plus 2 per distinct species. 0 with no stocked tank.
    constexpr int32_t kSpeciesVarietyBonus = 2;
    [[nodiscard]] int32_t VisitSatisfaction(std::span<const int16_t> stockedTankSatisfaction, uint32_t distinctSpecies);

    // The excitement rating in hundredths (D-3412): (150 + 60 x tanks + 40 x species + 80 with a shark) x clamp(mean
    // welfare, 96, 230) / 192. `meanWelfare` is over the stocked animals; tanks count whether stocked or not.
    [[nodiscard]] int32_t Excitement(uint32_t tanks, uint32_t distinctSpecies, bool hasShark, uint8_t meanWelfare);
    // The mean welfare at which Excitement adds and takes nothing: an aquarium with no animals rates at this.
    constexpr uint8_t kNeutralTankWelfare = 192;
    constexpr int32_t kAquariumIntensity = 30; // 0.30
    constexpr int32_t kAquariumNausea = 0;

    // Whether an escape artist breaks out at day start: it is stocked and its den security has reached 0 (D-3408).
    [[nodiscard]] bool OctopusEscapes(uint8_t denSecurity, bool escapeArtistStocked);
} // namespace OpenRCT2::Zoo
