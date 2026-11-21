/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../sim/AwardProvider.h"

#include <array>
#include <cstdint>

/**
 * The zoo's awards (D-1709) on the module award seam (D-1708): ids 17..21, offered one per month
 * round-robin after upstream's draw. Each is a pure predicate over ZooAwardFacts.
 */
namespace OpenRCT2::Zoo
{
    namespace ZooAwardId
    {
        constexpr auto kBestZoo = static_cast<AwardType>(Sim::kFirstModuleAward + 0);
        constexpr auto kBestAnimalCare = static_cast<AwardType>(Sim::kFirstModuleAward + 1);
        constexpr auto kWorstAnimalCare = static_cast<AwardType>(Sim::kFirstModuleAward + 2);
        constexpr auto kBestAnimalVariety = static_cast<AwardType>(Sim::kFirstModuleAward + 3);
        constexpr auto kMostLovedAnimals = static_cast<AwardType>(Sim::kFirstModuleAward + 4);
        // The zoo awards update (D-3548). Ids 22..25 are the new exhibit awards, 26 the gentle-ride award.
        constexpr auto kBestBreedingProgramme = static_cast<AwardType>(Sim::kFirstModuleAward + 5);
        constexpr auto kBestAquarium = static_cast<AwardType>(Sim::kFirstModuleAward + 6);
        constexpr auto kBestAnimalEncounters = static_cast<AwardType>(Sim::kFirstModuleAward + 7);
        constexpr auto kBestWalkThroughExhibits = static_cast<AwardType>(Sim::kFirstModuleAward + 8);
        constexpr auto kBestGentleRides = static_cast<AwardType>(Sim::kFirstModuleAward + 9);
    } // namespace ZooAwardId

    // Thresholds (D-1709). Welfare is 0-255.
    namespace ZooAwardThreshold
    {
        constexpr uint32_t kBestZooPens = 3;
        constexpr uint8_t kBestZooMeanWelfare = 192;
        constexpr uint16_t kBestZooParkRating = 600;
        constexpr uint32_t kBestCareAnimals = 6;
        constexpr uint8_t kBestCareMinWelfare = 160;
        constexpr uint8_t kPoorWelfare = 64;
        // Worst care when at least 1 in kPoorShareDivisor housed animals is poorly kept (25 %).
        constexpr uint32_t kPoorShareDivisor = 4;
        constexpr uint32_t kVarietySpecies = 4;
        constexpr uint8_t kVarietySpeciesMeanWelfare = 128;
        constexpr uint32_t kLovedGuests = 20;
        // Most loved when at least 1 in kLovedShareDivisor guests has a favourite species (25 %).
        constexpr uint32_t kLovedShareDivisor = 4;
        // Best gentle rides (D-3542): open gentle or transport rides of different types, each this exciting.
        constexpr uint32_t kGentleRideTypes = 2;
        constexpr uint16_t kGentleRideExcitement = 300; // 3.00, in ride-rating hundredths
    } // namespace ZooAwardThreshold

    // What the awards look at, taken from the animals, the guests and the park.
    struct ZooAwardFacts
    {
        uint32_t housedAnimals{};
        uint32_t unhousedAnimals{};
        uint32_t occupiedPens{};
        uint64_t housedWelfareSum{};
        uint8_t minHousedWelfare{ 255 }; // 255 when nothing is housed
        uint32_t poorlyKeptAnimals{};    // housed, welfare below kPoorWelfare
        uint32_t wellKeptSpecies{};      // housed species with mean welfare at least kVarietySpeciesMeanWelfare
        uint32_t guests{};
        uint32_t guestsWithFavouriteSpecies{};
        uint16_t parkRating{};
        // Distinct ride types among the open, uncrashed gentle or transport rides rated at least kGentleRideExcitement.
        uint32_t gentleRideTypes{};

        bool operator==(const ZooAwardFacts&) const = default;
    };

    [[nodiscard]] ZooAwardFacts CollectZooAwardFacts(const GameState_t& gameState, const Park::ParkData& park);

    // Whether the facts earn `award` on their own (no exclusions); false for ids that are not the zoo's.
    [[nodiscard]] bool IsZooAwardEarned(AwardType award, const ZooAwardFacts& facts);

    // Worst care and the two care awards exclude each other both ways.
    [[nodiscard]] bool IsZooAwardExcluded(AwardType award, AwardTypes active);

    // The awards the facts earn that are neither active nor excluded: the set the monthly rotation draws from
    // (D-3540). Worst care wins over the care awards when the facts earn both (an escape beside well-kept animals).
    [[nodiscard]] AwardTypes ZooAwardsEarned(const ZooAwardFacts& facts, AwardTypes active);

    class ZooAwardProvider final : public Sim::IAwardProvider
    {
    public:
        [[nodiscard]] std::span<const Sim::ModuleAwardDescriptor> descriptors() const override;
        [[nodiscard]] bool deserved(
            AwardType id, const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const override;
        // Collects the facts once for all the awards (D-3541).
        [[nodiscard]] AwardTypes earned(
            const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const override;
    };
} // namespace OpenRCT2::Zoo
