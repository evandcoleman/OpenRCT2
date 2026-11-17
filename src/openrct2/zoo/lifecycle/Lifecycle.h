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
#include "../ZooIdentifiers.h"
#include "PopulationLimits.h"

#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

namespace OpenRCT2::Zoo
{
    /**
     * Breeding and the animal lifecycle (M9, D-1901). Pure integer rules with no game context: the zoo module
     * builds LifeRecords from its animals once a day, calls AdvanceLifecycleDay and applies what comes back.
     * The only randomness is the injected LifecycleRng (ScenarioRand in the game), drawn in record order.
     */
    enum class AnimalSex : uint8_t
    {
        female,
        male,
        count,
    };

    enum class LifeStage : uint8_t
    {
        juvenile,
        adult,
        elder,
        count,
    };

    // Stable names, as the stats JSON and the plugin API report them.
    std::string_view AnimalSexName(AnimalSex sex);
    std::string_view LifeStageName(LifeStage stage);

    /**
     * A species' `properties.lifecycle` (D-1902). Days are game days. A species without the block has no
     * lifecycle: its animals neither age nor breed (M8 behaviour).
     */
    struct LifecycleParams
    {
        uint16_t maturityDays{ 90 };  // juvenile until this age
        uint16_t lifespanDays{ 730 }; // the species' typical age at death (each animal varies by ±10 %)
        uint8_t elderPercent{ 20 };   // the last share of its own lifespan an animal spends as an elder
        uint16_t gestationDays{ 30 };
        uint8_t litterMin{ 1 };
        uint8_t litterMax{ 1 };
        uint16_t breedingIntervalDays{ 90 }; // a mother's rest after a birth
        uint8_t conceptionChance{ 16 };      // per eligible day, out of 256
        uint8_t minBreedingWelfare{ 160 };

        bool operator==(const LifecycleParams&) const = default;
    };

    // Uniform in [0, max); 0 when max is 0.
    using LifecycleRng = std::function<uint32_t(uint32_t max)>;

    // The first age at which an animal with this lifespan is an elder (never before maturity).
    [[nodiscard]] uint16_t ElderAge(const LifecycleParams& params, uint16_t lifespanDays);
    [[nodiscard]] LifeStage StageFor(const LifecycleParams& params, uint16_t ageDays, uint16_t lifespanDays);

    // Animals a pen holds before SpaceTarget falls below 255: ⌊tiles ÷ spacePerAnimal⌋, or tiles with no space need.
    [[nodiscard]] uint32_t PenCapacity(uint32_t tiles, uint8_t spacePerAnimal);

    // A bought animal joins its pen as the rarer sex among its species there (female on a tie, D-1904).
    [[nodiscard]] AnimalSex PlacementSex(uint32_t females, uint32_t males);
    // A bought animal's lifespan: the species' base spread by ±10 % from its entity id, so no randomness is drawn.
    [[nodiscard]] uint16_t PlacedLifespan(const LifecycleParams& params, uint32_t entityId);
    // A newborn's lifespan, drawn in the same range.
    [[nodiscard]] uint16_t DrawLifespan(const LifecycleParams& params, const LifecycleRng& rng);

    // What selling an animal brings in (D-1908): a share of the price by stage, halved at worst by poor welfare.
    [[nodiscard]] money64 SaleValue(money64 price, LifeStage stage, uint8_t welfare);

    struct ConceptionInputs
    {
        LifeStage stage{ LifeStage::adult };
        AnimalSex sex{ AnimalSex::female };
        bool pregnant{};
        uint16_t cooldownDays{};
        uint8_t welfare{};
        bool housed{};
        bool breedingAllowed{};
        bool adultMaleInPen{}; // an adult male of her species shares her pen
        uint32_t penHeadcount{}; // every animal in the pen, any species
        uint32_t reservedYoung{}; // young already expected in the pen
        uint32_t capacity{};      // PenCapacity for her species
    };

    // A female may conceive only if her pen still has room for her largest litter (D-1905).
    [[nodiscard]] bool CanConceive(const LifecycleParams& params, const ConceptionInputs& inputs);

    struct BirthRoom
    {
        uint32_t penHeadcount{};
        uint32_t capacity{};
        uint32_t parkAnimals{};
        uint32_t freeEntities{};
        PopulationLimits limits;
    };

    // How many of `litter` young can be born: never past the pen's capacity, the park cap or the entity reserve.
    [[nodiscard]] uint8_t ClampLitter(uint8_t litter, const BirthRoom& room);

    // One animal as the daily pass sees it.
    struct LifeRecord
    {
        EnclosureId pen{ EnclosureId::GetNull() }; // null when unhoused
        ObjectEntryIndex species{ kObjectEntryIndexNull };
        AnimalSex sex{ AnimalSex::female };
        uint16_t ageDays{};
        uint16_t lifespanDays{};
        uint16_t pregnancyDays{};
        uint16_t cooldownDays{};
        uint8_t litter{}; // young expected; 0 when not pregnant
        uint8_t welfare{};

        [[nodiscard]] bool isPregnant() const
        {
            return litter > 0;
        }
        bool operator==(const LifeRecord&) const = default;
    };

    struct PenFacts
    {
        EnclosureId id;
        uint32_t tiles{};
        bool breedingAllowed{ true };
    };

    struct SpeciesLife
    {
        const LifecycleParams* lifecycle{}; // null: the species has no lifecycle
        uint8_t spacePerAnimal{};
    };
    using SpeciesLifeLookup = std::function<SpeciesLife(ObjectEntryIndex)>;

    struct PopulationCounts
    {
        uint32_t parkAnimals{};  // every animal in the park
        uint32_t freeEntities{}; // free entity slots
        PopulationLimits limits;
    };

    struct LifeBirth
    {
        size_t mother{};               // index into the records
        std::vector<LifeRecord> young; // in the mother's pen, age 0; may be empty when the pen filled up
    };

    struct LifecycleDay
    {
        std::vector<LifeRecord> records; // the input, a day older, same order and size
        std::vector<size_t> deaths;      // indices of animals that reached their lifespan, ascending
        std::vector<LifeBirth> births;   // in mother order
        uint32_t conceptions{};
    };

    /**
     * One game day for every animal, in record order: age, die at the lifespan (losing any pregnancy), count
     * down the rest after a birth, carry or deliver a pregnancy, or roll for conception. Records of species
     * without a lifecycle come back unchanged. `pens` is sorted by id; a pen missing from it holds no breeding.
     */
    [[nodiscard]] LifecycleDay AdvanceLifecycleDay(
        std::span<const LifeRecord> records, std::span<const PenFacts> pens, const SpeciesLifeLookup& species,
        const PopulationCounts& counts, const LifecycleRng& rng);
} // namespace OpenRCT2::Zoo
