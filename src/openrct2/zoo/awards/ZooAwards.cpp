/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAwards.h"

#include "ZooAwardFacts.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../SpriteIds.h"
#include "../../entity/EntityList.h"
#include "../../entity/Guest.h"
#include "../../localisation/StringIds.h"
#include "../../object/Object.h"
#include "../../object/ObjectManager.h"
#include "../../ride/Ride.h"
#include "../../ride/RideManager.hpp"
#include "../../world/ParkData.h"
#include "../ZooPark.h"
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

        // The fallback icon: upstream's trophy, used until the care group's images are available (D-3561).
        constexpr auto kIcon = static_cast<ImageIndex>(SPR_AWARD);
        constexpr std::string_view kCareGroupId = "zoo.scenery_group.care";
        // Award id - 15 is the icon's image in the care group: 2..11, after the tab and its preview.
        constexpr uint16_t kAwardImageOffset = 15;
        constexpr uint16_t kLastAwardImage = 11;

        // Registration order is the monthly rotation (D-1708): worst care comes round first, at a scenario's
        // first month boundary, so a neglected zoo hears about it at once.
        constexpr std::array<Sim::ModuleAwardDescriptor, 10> kDescriptors{ {
            { ZooAwardId::kBestZoo, true, STR_ZOO_AWARD_BEST_ZOO, STR_ZOO_NEWS_AWARD_BEST_ZOO, kIcon, "bestZoo" },
            { ZooAwardId::kWorstAnimalCare, false, STR_ZOO_AWARD_WORST_ANIMAL_CARE, STR_ZOO_NEWS_AWARD_WORST_ANIMAL_CARE,
              kIcon, "worstAnimalCare" },
            { ZooAwardId::kBestAnimalCare, true, STR_ZOO_AWARD_BEST_ANIMAL_CARE, STR_ZOO_NEWS_AWARD_BEST_ANIMAL_CARE, kIcon,
              "bestAnimalCare" },
            { ZooAwardId::kBestAnimalVariety, true, STR_ZOO_AWARD_BEST_ANIMAL_VARIETY,
              STR_ZOO_NEWS_AWARD_BEST_ANIMAL_VARIETY, kIcon, "bestAnimalVariety" },
            { ZooAwardId::kMostLovedAnimals, true, STR_ZOO_AWARD_MOST_LOVED_ANIMALS, STR_ZOO_NEWS_AWARD_MOST_LOVED_ANIMALS,
              kIcon, "mostLovedAnimals" },
            { ZooAwardId::kBestBreedingProgramme, true, STR_ZOO_AWARD_BEST_BREEDING_PROGRAMME,
              STR_ZOO_NEWS_AWARD_BEST_BREEDING_PROGRAMME, kIcon, "bestBreedingProgramme" },
            { ZooAwardId::kBestAquarium, true, STR_ZOO_AWARD_BEST_AQUARIUM, STR_ZOO_NEWS_AWARD_BEST_AQUARIUM, kIcon,
              "bestAquarium" },
            { ZooAwardId::kBestAnimalEncounters, true, STR_ZOO_AWARD_BEST_ANIMAL_ENCOUNTERS,
              STR_ZOO_NEWS_AWARD_BEST_ANIMAL_ENCOUNTERS, kIcon, "bestAnimalEncounters" },
            { ZooAwardId::kBestWalkThroughExhibits, true, STR_ZOO_AWARD_BEST_WALK_THROUGH_EXHIBITS,
              STR_ZOO_NEWS_AWARD_BEST_WALK_THROUGH_EXHIBITS, kIcon, "bestWalkThroughExhibits" },
            // The script name differs from upstream's "bestGentleRides", which names upstream's own (hidden) award.
            { ZooAwardId::kBestGentleRides, true, STR_ZOO_AWARD_BEST_GENTLE_RIDES, STR_ZOO_NEWS_AWARD_BEST_GENTLE_RIDES, kIcon,
              "bestGentleZooRides" },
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

        // Distinct ride types among the open gentle or transport rides that are exciting enough (D-3542), and boat hire
        // by type (D-3549): its ride entry is in the water category, which is not counted whole. The zoo ride set (D-2801)
        // is the carousel, observation tower, boat hire and the railways.
        bool IsGentleZooRide(const RideObjectEntry& entry, ride_type_t type)
        {
            return type == RIDE_TYPE_BOAT_HIRE || RideEntryHasCategory(entry, RideCategory::gentle)
                || RideEntryHasCategory(entry, RideCategory::transport);
        }

        uint32_t CountGentleRideTypes(const GameState_t& gameState)
        {
            // Not in an upstream park: its rides have no zoo to be gentle in, and its awards stay upstream's (D-1708).
            if (!IsZooPark())
                return 0;
            std::set<ride_type_t> types;
            for (const auto& ride : RideManager(gameState))
            {
                const auto* entry = ride.getRideEntry();
                if (entry == nullptr || ride.status != RideStatus::open || ride.flags.has(RideFlag::crashed)
                    || ride.ratings.isNull() || ride.ratings.excitement < kGentleRideExcitement)
                    continue;
                if (IsGentleZooRide(*entry, ride.type))
                    types.insert(ride.type);
            }
            return static_cast<uint32_t>(types.size());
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
        facts.gentleRideTypes = CountGentleRideTypes(gameState);
        facts = WithBirthFacts(std::move(facts), gameState);
        facts = WithAquariumFacts(std::move(facts), gameState);
        facts = WithEncounterFacts(std::move(facts), gameState);
        return WithWalkThroughFacts(std::move(facts), gameState);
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
            case ZooAwardId::kBestGentleRides:
                return facts.gentleRideTypes >= kGentleRideTypes;
            case ZooAwardId::kBestBreedingProgramme:
                return facts.zooBornRecent >= kBreedingBorn && facts.zooBornRecentSpecies >= kBreedingSpecies;
            case ZooAwardId::kBestAquarium:
                return facts.aquariumStockedTanks >= kAquariumTanks && facts.aquariumTankKinds >= kAquariumTankKinds
                    && facts.aquariumSpecies >= kAquariumSpecies && facts.aquariumMinCondition >= kAquariumMinCondition;
            case ZooAwardId::kBestAnimalEncounters:
                return facts.encounterKiosksOpen >= kEncounterKiosks && facts.encountersSold >= kEncountersSold
                    && !facts.encounterCapBreached;
            case ZooAwardId::kBestWalkThroughExhibits:
                return facts.walkThroughMeanWelfare >= kWalkThroughWelfare && facts.walkThroughViewers >= kWalkThroughViewers;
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

    ImageIndex ZooAwardIcon(AwardType id, std::optional<ZooImageRange> careGroup, ImageIndex fallback)
    {
        const auto first = static_cast<uint16_t>(ZooAwardId::kBestZoo);
        const auto last = static_cast<uint16_t>(ZooAwardId::kBestGentleRides);
        const auto value = static_cast<uint16_t>(id);
        if (!careGroup.has_value() || value < first || value > last)
            return fallback;
        const auto image = value - kAwardImageOffset;
        if (careGroup->count <= static_cast<uint32_t>(kLastAwardImage))
            return fallback;
        return careGroup->base + static_cast<ImageIndex>(image);
    }

    ImageIndex ZooAwardProvider::icon(const Sim::ModuleAwardDescriptor& descriptor) const
    {
        auto* context = GetContext();
        const auto* group = context == nullptr
            ? nullptr
            : context->GetObjectManager().GetLoadedObject(ObjectEntryDescriptor(ObjectType::sceneryGroup, kCareGroupId));
        std::optional<ZooImageRange> range;
        if (group != nullptr)
            range = ZooImageRange{ group->GetBaseImageId(), group->GetNumImages() };
        return ZooAwardIcon(descriptor.id, range, descriptor.icon);
    }

    AwardTypes ZooAwardProvider::earned(const GameState_t& gameState, const Park::ParkData& park, AwardTypes active) const
    {
        return ZooAwardsEarned(CollectZooAwardFacts(gameState, park), active);
    }
} // namespace OpenRCT2::Zoo
