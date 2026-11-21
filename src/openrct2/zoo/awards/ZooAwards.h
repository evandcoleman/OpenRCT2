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
#include <optional>

/**
 * The zoo's awards (D-1709, D-3540..D-3549) on the module award seam (D-1708): ids 17..26, one offered per month
 * after upstream's draw, rotating over the awards currently earned (D-3540). Each is a pure predicate over ZooAwardFacts.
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
        constexpr uint16_t kGentleRideExcitement = 100; // 1.00, in ride-rating hundredths
        // Best breeding programme (D-3547): animals born in the zoo in the last 12 months, over several species.
        constexpr uint32_t kBreedingBorn = 4;
        constexpr uint32_t kBreedingSpecies = 2;
        constexpr uint32_t kBreedingWindowMonths = 12;
        // Best aquarium: one aquarium with this many stocked tanks of this many kinds and species, none run down.
        constexpr uint32_t kAquariumTanks = 2;
        constexpr uint32_t kAquariumTankKinds = 2;
        constexpr uint32_t kAquariumSpecies = 2;
        constexpr uint8_t kAquariumMinCondition = 127; // half of kTankFull: water, food and (octopus den) security
        // Best animal encounters: sessions served over the whole game, at an open kiosk, with the welfare cap held.
        constexpr uint32_t kEncounterKiosks = 1;
        constexpr uint32_t kEncountersSold = 60;
        // Best walk-through exhibits: an aviary or water exhibit this well kept that this many guests have viewed.
        constexpr uint8_t kWalkThroughWelfare = 160;
        constexpr uint32_t kWalkThroughViewers = 30;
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
        // Animals born in the zoo within kBreedingWindowMonths, and the species among them (D-3545).
        uint32_t zooBornRecent{};
        uint32_t zooBornRecentSpecies{};
        // The open aquarium that does best (one that earns the award, else the one with most stocked tanks): its stocked
        // tanks, their distinct kinds, its distinct species and the lowest water, food or den security of a stocked tank.
        uint32_t aquariumStockedTanks{};
        uint32_t aquariumTankKinds{};
        uint32_t aquariumSpecies{};
        uint8_t aquariumMinCondition{ 255 };
        // Encounters (D-3546): sessions served over the whole game, kiosks selling now, and whether the welfare cap is
        // breached (an animal at kMaxStress, or one on show below the server welfare floor).
        uint32_t encountersSold{};
        uint32_t encounterKiosksOpen{};
        bool encounterCapBreached{};
        // The aviary or water exhibit that does best: its mean welfare and the guests in the park who have viewed it.
        uint8_t walkThroughMeanWelfare{};
        uint32_t walkThroughViewers{};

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

    // A loaded object's images: the index of its first and how many it has.
    struct ZooImageRange
    {
        ImageIndex base{};
        uint32_t count{};
    };

    // The icons are images 2..11 of the care scenery group, in award id order, so award `id` is image `id - 15` (D-3561).
    // `fallback` (upstream's trophy) answers when the group is not loaded or lacks them, as an older group does.
    [[nodiscard]] ImageIndex ZooAwardIcon(AwardType id, std::optional<ZooImageRange> careGroup, ImageIndex fallback);

    class ZooAwardProvider final : public Sim::IAwardProvider
    {
    public:
        [[nodiscard]] std::span<const Sim::ModuleAwardDescriptor> descriptors() const override;
        [[nodiscard]] bool deserved(
            AwardType id, const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const override;
        // Collects the facts once for all the awards (D-3541).
        [[nodiscard]] AwardTypes earned(
            const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const override;
        // The care scenery group's images, once it is loaded with them (D-3561).
        [[nodiscard]] ImageIndex icon(const Sim::ModuleAwardDescriptor& descriptor) const override;
    };
} // namespace OpenRCT2::Zoo
