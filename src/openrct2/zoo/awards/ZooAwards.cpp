/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAwards.h"

#include "../../GameState.h"
#include "../../SpriteIds.h"
#include "../../entity/EntityList.h"
#include "../../entity/Guest.h"
#include "../../localisation/StringIds.h"
#include "../../world/ParkData.h"
#include "../ZooState.h"
#include "../entity/Animal.h"

#include <algorithm>
#include <map>
#include <set>

namespace OpenRCT2::Zoo
{
    namespace
    {
        using namespace ZooAwardThreshold;

        constexpr auto kIcon = static_cast<ImageIndex>(SPR_AWARD); // per-award icons in M10 (D-1713)

        // Registration order is the monthly rotation (D-1708): worst care comes round first, at a scenario's
        // first month boundary, so a neglected zoo hears about it at once.
        constexpr std::array<Sim::ModuleAwardDescriptor, 5> kDescriptors{ {
            { ZooAwardId::kBestZoo, true, STR_ZOO_AWARD_BEST_ZOO, STR_ZOO_NEWS_AWARD_BEST_ZOO, kIcon, "bestZoo" },
            { ZooAwardId::kWorstAnimalCare, false, STR_ZOO_AWARD_WORST_ANIMAL_CARE, STR_ZOO_NEWS_AWARD_WORST_ANIMAL_CARE,
              kIcon, "worstAnimalCare" },
            { ZooAwardId::kBestAnimalCare, true, STR_ZOO_AWARD_BEST_ANIMAL_CARE, STR_ZOO_NEWS_AWARD_BEST_ANIMAL_CARE, kIcon,
              "bestAnimalCare" },
            { ZooAwardId::kBestAnimalVariety, true, STR_ZOO_AWARD_BEST_ANIMAL_VARIETY,
              STR_ZOO_NEWS_AWARD_BEST_ANIMAL_VARIETY, kIcon, "bestAnimalVariety" },
            { ZooAwardId::kMostLovedAnimals, true, STR_ZOO_AWARD_MOST_LOVED_ANIMALS, STR_ZOO_NEWS_AWARD_MOST_LOVED_ANIMALS,
              kIcon, "mostLovedAnimals" },
        } };

        struct SpeciesWelfare
        {
            uint64_t sum{};
            uint32_t count{};
        };

        uint32_t CountGuestsWithFavourite(const GameState_t& gameState)
        {
            const auto* zoo = gameState.modules.find<ZooState>();
            if (zoo == nullptr)
                return 0;
            uint32_t count = 0;
            for (const auto* guest : EntityList<Guest>())
            {
                if (guest->outsideOfPark)
                    continue;
                const auto* record = zoo->viewHistory.find(guest->id, guest->peepId);
                if (record != nullptr && record->favouriteSpecies != kObjectEntryIndexNull)
                    count++;
            }
            return count;
        }

        // Mean >= threshold, in integers.
        bool MeanAtLeast(uint64_t sum, uint32_t count, uint8_t threshold)
        {
            return count > 0 && sum >= uint64_t{ threshold } * count;
        }
    } // namespace

    ZooAwardFacts CollectZooAwardFacts(const GameState_t& gameState, const Park::ParkData& park)
    {
        ZooAwardFacts facts;
        std::set<EnclosureId> pens;
        std::map<ObjectEntryIndex, SpeciesWelfare> species;
        for (const auto* animal : EntityList<Animal>())
        {
            if (!animal->isHoused() || animal->enclosure.IsNull())
            {
                facts.unhousedAnimals++;
                continue;
            }
            facts.housedAnimals++;
            facts.housedWelfareSum += animal->welfare;
            facts.minHousedWelfare = std::min(facts.minHousedWelfare, animal->welfare);
            if (animal->welfare < kPoorWelfare)
                facts.poorlyKeptAnimals++;
            pens.insert(animal->enclosure);
            auto& entry = species[animal->speciesIndex];
            entry.sum += animal->welfare;
            entry.count++;
        }
        facts.occupiedPens = static_cast<uint32_t>(pens.size());
        facts.wellKeptSpecies = static_cast<uint32_t>(std::count_if(species.begin(), species.end(), [](const auto& entry) {
            return MeanAtLeast(entry.second.sum, entry.second.count, kVarietySpeciesMeanWelfare);
        }));
        facts.guests = park.numGuestsInPark;
        facts.guestsWithFavouriteSpecies = CountGuestsWithFavourite(gameState);
        facts.parkRating = park.rating;
        return facts;
    }

    bool IsZooAwardEarned(AwardType award, const ZooAwardFacts& facts)
    {
        switch (award)
        {
            case ZooAwardId::kBestZoo:
                return facts.occupiedPens >= kBestZooPens && facts.unhousedAnimals == 0
                    && MeanAtLeast(facts.housedWelfareSum, facts.housedAnimals, kBestZooMeanWelfare)
                    && facts.parkRating >= kBestZooParkRating;
            case ZooAwardId::kBestAnimalCare:
                return facts.housedAnimals >= kBestCareAnimals && facts.minHousedWelfare >= kBestCareMinWelfare;
            case ZooAwardId::kWorstAnimalCare:
                return facts.unhousedAnimals > 0
                    || (facts.housedAnimals > 0 && facts.poorlyKeptAnimals * kPoorShareDivisor >= facts.housedAnimals);
            case ZooAwardId::kBestAnimalVariety:
                return facts.wellKeptSpecies >= kVarietySpecies;
            case ZooAwardId::kMostLovedAnimals:
                return facts.guests >= kLovedGuests
                    && facts.guestsWithFavouriteSpecies * kLovedShareDivisor >= facts.guests;
            default:
                return false;
        }
    }

    bool IsZooAwardExcluded(AwardType award, AwardTypes active)
    {
        switch (award)
        {
            case ZooAwardId::kBestZoo:
            case ZooAwardId::kBestAnimalCare:
                return active.has(ZooAwardId::kWorstAnimalCare);
            case ZooAwardId::kWorstAnimalCare:
                return active.has(ZooAwardId::kBestZoo) || active.has(ZooAwardId::kBestAnimalCare);
            default:
                return false;
        }
    }

    std::span<const Sim::ModuleAwardDescriptor> ZooAwardProvider::descriptors() const
    {
        return kDescriptors;
    }

    bool ZooAwardProvider::deserved(
        AwardType id, const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const
    {
        return !IsZooAwardExcluded(id, active) && IsZooAwardEarned(id, CollectZooAwardFacts(gameState, park));
    }

    AwardTypes ZooAwardsEarned(const ZooAwardFacts& facts, AwardTypes active)
    {
        AwardTypes result;
        for (const auto& descriptor : kDescriptors)
        {
            if (!active.has(descriptor.id) && !IsZooAwardExcluded(descriptor.id, active) && IsZooAwardEarned(descriptor.id, facts))
                result.set(descriptor.id);
        }
        if (result.has(ZooAwardId::kWorstAnimalCare))
        {
            result.unset(ZooAwardId::kBestZoo);
            result.unset(ZooAwardId::kBestAnimalCare);
        }
        return result;
    }

    AwardTypes ZooAwardProvider::earned(const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const
    {
        return ZooAwardsEarned(CollectZooAwardFacts(gameState, park), active);
    }
} // namespace OpenRCT2::Zoo
